#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod clipboard;
mod desktop;
mod fonts;
mod library;
mod shortcut_capture;
mod store;
mod templates;
mod tray_menu;

use std::{collections::HashSet, fs, sync::Mutex, time::Duration};

use base64::{engine::general_purpose::STANDARD, Engine};
use serde::{Deserialize, Serialize};
use serde_json::Value;
use tauri::{
    http::Response, AppHandle, Emitter, Manager, PhysicalPosition, RunEvent, WebviewWindow,
    WindowEvent,
};
use tauri_plugin_global_shortcut::{GlobalShortcutExt, Shortcut, ShortcutState};
use tauri_plugin_notification::NotificationExt;
use tauri_plugin_opener::OpenerExt;
use uuid::Uuid;

use store::{
    err, now, task_progress, Color, CompletionStamp, Note, Preferences, Result, ShortcutKeys, Store,
};

const ACTIONS: [&str; 5] = ["new", "show", "hide", "search", "clipboard"];

#[derive(Default)]
struct Shortcuts(Mutex<Vec<(usize, Shortcut)>>);

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct Overview {
    unavailable_shortcuts: Vec<usize>,
    preferences: Preferences,
    archived: Vec<Note>,
    active: usize,
    data_path: String,
}

#[tauri::command]
fn get_note(app: AppHandle, id: String) -> Result<Note> {
    app.state::<Store>().read(|data| data.note(&id).cloned())
}

#[tauri::command]
fn overview(app: AppHandle) -> Overview {
    let store = app.state::<Store>();
    store.read(|data| {
        let mut archived: Vec<_> = data
            .notes
            .iter()
            .filter(|note| note.archived_at.is_some())
            .cloned()
            .collect();
        archived.sort_by_key(|note| std::cmp::Reverse(note.archived_at));
        Overview {
            unavailable_shortcuts: {
                let state = app.state::<Shortcuts>();
                let active = state.0.lock().unwrap();
                data.preferences
                    .shortcuts
                    .iter()
                    .enumerate()
                    .filter(|(i, key)| !key.is_empty() && !active.iter().any(|(j, _)| j == i))
                    .map(|(i, _)| i)
                    .collect()
            },
            active: data.notes.len() - archived.len(),
            archived,
            preferences: data.preferences.clone(),
            data_path: store.root.read().unwrap().to_string_lossy().into_owned(),
        }
    })
}

#[tauri::command]
async fn ready(app: AppHandle, window: WebviewWindow, focus: bool) -> Result<()> {
    if let Some(id) = window.label().strip_prefix("note-") {
        let note = get_note(app.clone(), id.into())?;
        if note.hidden || note.archived_at.is_some() || note.edge.is_some() {
            return Ok(());
        }
    }
    window.show().map_err(err)?;
    if focus {
        let _ = window.set_focus();
    }
    Ok(())
}

#[tauri::command]
fn note_presented(app: AppHandle, window: WebviewWindow) -> Result<()> {
    let Some(id) = window.label().strip_prefix("note-") else {
        return Ok(());
    };
    let editor_is_visible = app.state::<Store>().read(|data| {
        data.note(id)
            .is_ok_and(|note| note.edge.is_none() && !note.hidden && note.archived_at.is_none())
    });
    if editor_is_visible {
        desktop::finish_presentation(&app, id);
    }
    Ok(())
}

#[tauri::command]
fn note_hidden(app: AppHandle, window: WebviewWindow) -> Result<()> {
    if let Some(id) = window.label().strip_prefix("note-") {
        desktop::hide_if_requested(&app, &window, id)?;
    }
    Ok(())
}

#[derive(Deserialize)]
#[serde(tag = "kind", content = "value", rename_all = "camelCase")]
enum Change {
    Color(Color),
    CustomColor(String),
    Pinned(bool),
    Opacity(u8),
    FontFamily(Option<String>),
    Reminder(Option<u64>),
}

#[tauri::command]
async fn change_note(app: AppHandle, id: String, change: Change) -> Result<Note> {
    let note = app.state::<Store>().update(|data| {
        let note = data.note_mut(&id)?;
        match change {
            Change::Color(color) => {
                note.color = color;
                note.custom_color = None;
            }
            Change::CustomColor(ref color) => {
                if color.len() != 7
                    || !color.starts_with('#')
                    || !color.as_bytes()[1..].iter().all(u8::is_ascii_hexdigit)
                {
                    return Err("请输入六位十六进制颜色，例如 #E5D8FA".into());
                }
                note.custom_color = Some(color.to_uppercase());
            }
            Change::Pinned(pinned) => note.pinned = pinned,
            Change::Opacity(opacity) => note.opacity = opacity.clamp(35, 100),
            Change::FontFamily(ref family) => {
                if family.as_ref().is_some_and(|name| {
                    name.is_empty()
                        || name.chars().count() > 128
                        || name.chars().any(char::is_control)
                }) {
                    return Err("字体名称无效".into());
                }
                note.font_family = family.clone();
            }
            Change::Reminder(at) => {
                if at.is_some_and(|time| time <= now()) {
                    return Err("请选择未来的时间".into());
                }
                note.reminder_at = at;
                note.reminder_fired = false;
            }
        }
        Ok(note.clone())
    })?;
    if let Some(window) = desktop::window_for(&app, &id) {
        if matches!(change, Change::Pinned(_)) {
            window.set_always_on_top(note.pinned).map_err(err)?;
        }
        let _ = desktop::emit_note(&window, &note);
    }
    if note.edge.is_some() {
        desktop::refresh_docks(&app);
    }
    Ok(note)
}

#[tauri::command]
async fn save_document(
    app: AppHandle,
    id: String,
    doc: Value,
    preview: String,
    title: String,
) -> Result<()> {
    let title: String = title.trim().chars().take(120).collect();
    let preview: String = preview.chars().take(500).collect();
    let window = desktop::window_for(&app, &id);
    let (update_title, update_dock) = app.state::<Store>().update(move |data| {
        let note = data.note_mut(&id)?;
        let summary = note.summary().to_owned();
        let previous_tasks = note.edge.map(|_| task_progress(&note.doc));
        note.doc = doc;
        note.preview = preview;
        note.title = title;
        let changed = summary != note.summary();
        let tasks_changed =
            previous_tasks.is_some_and(|previous| previous != task_progress(&note.doc));
        Ok((
            changed.then(|| desktop::note_title(note.summary())),
            note.edge.is_some() && (changed || tasks_changed),
        ))
    })?;
    if let (Some(window), Some(title)) = (window, update_title) {
        let _ = window.set_title(&title);
    }
    if update_dock {
        desktop::refresh_docks(&app);
    }
    let _ = app.emit_to("search", "note-document-changed", ());
    Ok(())
}

#[tauri::command]
async fn start_note_drag(window: WebviewWindow, id: String, x: i32, y: i32) -> Result<()> {
    if window.label() != format!("note-{id}") {
        return Err("便签窗口无效".into());
    }
    desktop::begin_drag(&window, id, PhysicalPosition::new(x, y))
}

#[tauri::command]
async fn expand_note(app: AppHandle, id: String) -> Result<()> {
    let note = get_note(app.clone(), id.clone())?;
    if let Some(edge) = note.edge {
        let bounds = desktop::expanded_bounds(&app, &note);
        desktop::start_presentation(&app, &note, edge);
        let saved = app.state::<Store>().update(|data| {
            let note = data.note_mut(&id)?;
            note.edge = None;
            note.bounds = Some(bounds);
            Ok(note.clone())
        })?;
        let editor = desktop::window_for(&app, &id);
        let prepared = (|| -> Result<()> {
            if let Some(window) = editor.as_ref() {
                window
                    .set_position(PhysicalPosition::new(bounds.x, bounds.y))
                    .map_err(err)?;
                window
                    .emit_to(
                        tauri::EventTarget::webview_window(window.label()),
                        "note-expanded",
                        edge,
                    )
                    .map_err(err)?;
            }
            desktop::show(&app, &saved, true)
        })();
        if let Err(error) = prepared {
            desktop::finish_presentation(&app, &id);
            app.state::<Store>().update(|data| {
                let reverted = data.note_mut(&id)?;
                reverted.edge = note.edge;
                reverted.bounds = note.bounds;
                Ok(())
            })?;
            return Err(error);
        }
    }
    Ok(())
}

#[tauri::command]
async fn add_image(app: AppHandle, id: String, payload: String) -> Result<String> {
    if payload.len() > store::MAX_IMAGE_BYTES.div_ceil(3) * 4 {
        return Err("图片不能超过 10 MB".into());
    }
    let bytes = STANDARD.decode(payload).map_err(err)?;
    let id = Uuid::parse_str(&id).map_err(err)?.to_string();
    let store = app.state::<Store>();
    let data = store.data.lock().unwrap();
    data.note(&id)?;
    let root = store.root.read().unwrap();
    store::write_image(&root, &id, &bytes)
}

#[tauri::command]
async fn clipboard_image(window: WebviewWindow, path: String) -> Result<String> {
    if !window.label().starts_with("note-") {
        return Err("请在便签中复制图片".into());
    }
    let store = window.state::<Store>();
    let root = store.root.read().unwrap();
    let (file, mime) = store::attachment_path(&root, &path).ok_or("便签图片地址无效")?;
    let bytes = fs::read(file).map_err(err)?;
    Ok(format!("data:{mime};base64,{}", STANDARD.encode(bytes)))
}

#[tauri::command]
fn open_link(app: AppHandle, url: String) -> Result<()> {
    let parsed = tauri::Url::parse(&url).map_err(err)?;
    if !matches!(parsed.scheme(), "https" | "http" | "mailto") {
        return Err("链接协议不受支持".into());
    }
    app.opener()
        .open_url(parsed.as_str(), None::<&str>)
        .map_err(err)
}

#[tauri::command]
fn open_data_folder(app: AppHandle) -> Result<()> {
    app.opener()
        .open_path(
            app.state::<Store>().root.read().unwrap().to_string_lossy(),
            None::<&str>,
        )
        .map_err(err)
}

#[tauri::command]
async fn choose_data_folder(app: AppHandle, window: WebviewWindow) -> Result<Option<String>> {
    if window.label() != "settings" {
        return Err("请在偏好设置中更改存储位置".into());
    }
    let Some(folder) = rfd::AsyncFileDialog::new()
        .set_parent(&window)
        .set_title("选择 DNote 便签的数据文件夹位置")
        .pick_folder()
        .await
    else {
        return Ok(None);
    };
    let result = app.state::<Store>().relocate(folder.path());
    let _ = app.emit("desktop-changed", ());
    result.map(|path| Some(path.to_string_lossy().into_owned()))
}

#[tauri::command]
fn startup_enabled(window: WebviewWindow) -> Result<bool> {
    startup_entry(&window)?.is_enabled().map_err(err)
}

#[tauri::command]
fn set_startup_enabled(window: WebviewWindow, enabled: bool) -> Result<()> {
    let startup = startup_entry(&window)?;
    if enabled {
        startup.enable().map_err(err)
    } else {
        startup.disable().map_err(err)
    }
}

fn startup_entry(window: &WebviewWindow) -> Result<auto_launch::AutoLaunch> {
    if window.label() != "settings" {
        return Err("请在偏好设置中更改开机启动".into());
    }
    let exe = std::env::current_exe().map_err(err)?;
    Ok(auto_launch::AutoLaunch::new(
        &window.package_info().name,
        exe.to_str().ok_or("无法读取应用路径")?,
        auto_launch::WindowsEnableMode::CurrentUser,
        &[] as &[&str],
    ))
}

#[tauri::command]
fn default_note_font(app: AppHandle) -> Option<String> {
    app.state::<Store>()
        .read(|data| data.preferences.font_family.clone())
}

#[tauri::command]
fn completion_stamp(store: tauri::State<'_, Store>) -> CompletionStamp {
    store.read(|data| data.preferences.completion_stamp)
}

#[tauri::command]
async fn set_preferences(
    app: AppHandle,
    preferences: Preferences,
    shortcut_indices: Option<Vec<usize>>,
) -> Result<Preferences> {
    let (send, mut receive) = tauri::async_runtime::channel(1);
    let handle = app.clone();
    app.run_on_main_thread(move || {
        let _ = send.try_send(update_preferences(
            &handle,
            preferences,
            shortcut_indices.unwrap_or_default(),
        ));
    })
    .map_err(err)?;
    receive
        .recv()
        .await
        .ok_or_else(|| "无法保存偏好设置".to_owned())?
}

fn update_preferences(
    app: &AppHandle,
    preferences: Preferences,
    mut indices: Vec<usize>,
) -> Result<Preferences> {
    let store = app.state::<Store>();
    let previous = store.read(|data| data.preferences.clone());
    indices
        .extend((0..ACTIONS.len()).filter(|&i| preferences.shortcuts[i] != previous.shortcuts[i]));
    if !indices.is_empty() {
        apply_shortcuts(app, &preferences.shortcuts, &indices)?;
    }
    let result = store.update(|data| {
        data.preferences = preferences.clone();
        Ok(preferences)
    });
    if let Ok(saved) = &result {
        let _ = app.emit("default-font-changed", &saved.font_family);
        if saved.completion_stamp != previous.completion_stamp {
            let _ = app.emit("completion-stamp-changed", saved.completion_stamp);
        }
    } else {
        let _ = apply_shortcuts(
            app,
            &store.read(|data| data.preferences.shortcuts.clone()),
            &[],
        );
    }
    result
}

fn apply_shortcuts(app: &AppHandle, values: &ShortcutKeys, required: &[usize]) -> Result<()> {
    let mut requested = Vec::new();
    let mut seen = HashSet::new();
    let manager = app.global_shortcut();
    let state = app.state::<Shortcuts>();
    let mut active = state.0.lock().unwrap();
    for (index, value) in values
        .iter()
        .enumerate()
        .filter(|(_, value)| !value.is_empty())
    {
        let key = value
            .parse::<Shortcut>()
            .map_err(|_| format!("无法识别快捷键 {value}"))?;
        if !value.contains('+') || !seen.insert(key.id()) {
            return Err("每组快捷键需要修饰键，且不能重复".into());
        }
        requested.push((index, key));
    }
    let mut usable = Vec::new();
    let mut added = Vec::new();
    for (index, key) in requested {
        if !active.iter().any(|(_, existing)| existing == &key) {
            if manager.register(key).is_err() {
                if required.contains(&index) {
                    for key in added {
                        let _ = manager.unregister(key);
                    }
                    return Err(format!(
                        "{} 已被占用或由系统保留，请换一组键。",
                        values[index]
                    ));
                }
                continue;
            }
            added.push(key);
        }
        usable.push((index, key));
    }
    for (_, key) in active.iter() {
        if !usable.iter().any(|(_, current)| current == key) {
            let _ = manager.unregister(*key);
        }
    }
    *active = usable;
    Ok(())
}

#[tauri::command]
async fn note_action(app: AppHandle, id: String, action: String) -> Result<()> {
    let store = app.state::<Store>();
    let window = desktop::window_for(&app, &id);
    let bounds = window.as_ref().and_then(desktop::bounds_of);
    let note = store.update(|data| {
        if action == "delete" {
            let note = data.note(&id)?.clone();
            data.notes.retain(|item| item.id != id);
            return Ok(note);
        }
        let note = data.note_mut(&id)?;
        if note.edge.is_none() {
            note.bounds = bounds.or(note.bounds);
        }
        match action.as_str() {
            "hide" => note.hidden = true,
            "archive" => {
                note.hidden = true;
                note.archived_at = Some(now());
                note.reminder_at = None;
                note.reminder_fired = false;
            }
            "restore" => {
                note.archived_at = None;
                note.hidden = false;
            }
            _ => return Err("未知操作".into()),
        }
        Ok(note.clone())
    })?;
    match action.as_str() {
        "restore" => desktop::show(&app, &note, true)?,
        "hide" => {
            if let Some(window) = window {
                desktop::request_hide(&window, &id)?;
            }
        }
        "archive" | "delete" => {
            if let Some(window) = window {
                window.destroy().map_err(err)?;
            }
            if action == "archive" {
                let _ = desktop::undo_popup(&app, &id, note.bounds);
            } else if let Ok(id) = Uuid::parse_str(&id) {
                let root = store.root.read().unwrap();
                let path = root.join("attachments").join(id.to_string());
                if let Err(error) = fs::remove_dir_all(path) {
                    if error.kind() != std::io::ErrorKind::NotFound {
                        let _ = app.emit("app-error", err(error));
                    }
                }
            }
        }
        _ => {}
    }
    desktop_changed(&app);
    Ok(())
}

fn desktop_changed(app: &AppHandle) {
    desktop::refresh_docks(app);
    let _ = app.emit("desktop-changed", ());
}

fn add_note(app: &AppHandle) -> Result<()> {
    create_note(app, Note::default(), None)
}

fn create_note(app: &AppHandle, mut note: Note, image: Option<&[u8]>) -> Result<()> {
    note.last_used = now();
    let note = app.state::<Store>().insert_note(note, image)?;
    let presented = desktop::show(app, &note, true);
    desktop_changed(app);
    presented
}

fn set_visibility(app: &AppHandle, show: bool) -> Result<()> {
    let store = app.state::<Store>();
    let bounds = if show {
        Vec::new()
    } else {
        let visible = store.read(|data| {
            data.notes
                .iter()
                .filter(|note| !note.hidden && note.edge.is_none())
                .map(|note| note.id.clone())
                .collect::<Vec<_>>()
        });
        visible
            .into_iter()
            .filter_map(|id| {
                let window = desktop::window_for(app, &id)?;
                Some((id, desktop::bounds_of(&window)?))
            })
            .collect()
    };
    let notes = store.update(|data| {
        let mut notes = Vec::new();
        for note in data
            .notes
            .iter_mut()
            .filter(|note| note.archived_at.is_none())
        {
            if !show && note.edge.is_none() {
                if let Some((_, bounds)) = bounds.iter().find(|(id, _)| id == &note.id) {
                    note.bounds = Some(*bounds);
                }
            }
            note.hidden = !show;
            notes.push(note.clone());
        }
        Ok(notes)
    })?;
    let mut first_error = None;
    for (index, note) in notes.iter().enumerate() {
        if show {
            if let Err(error) = desktop::show(app, note, index + 1 == notes.len()) {
                first_error.get_or_insert(error);
            }
        } else {
            if let Some(window) = desktop::window_for(app, &note.id) {
                let _ = window.emit_to(
                    tauri::EventTarget::webview_window(window.label()),
                    "flush-document",
                    (),
                );
                if let Err(error) = desktop::request_hide(&window, &note.id) {
                    first_error.get_or_insert(error);
                }
            }
        }
    }
    desktop_changed(app);
    first_error.map_or(Ok(()), Err)
}

#[tauri::command]
async fn app_action(app: AppHandle, action: String) -> Result<()> {
    match action.as_str() {
        "recent" => {
            let recent = app.state::<Store>().read(|data| {
                data.notes
                    .iter()
                    .filter(|n| n.archived_at.is_none())
                    .max_by_key(|n| n.last_used)
                    .map(|n| n.id.clone())
            });
            if let Some(id) = recent {
                open_tray_note(app, id).await
            } else {
                add_note(&app)
            }
        }
        "new" => add_note(&app),
        "clipboard" => clipboard::capture(&app),
        "show" => set_visibility(&app, true),
        "hide" => set_visibility(&app, false),
        "settings" | "archive" | "search" | "templates" | "today" => {
            if action == "search" {
                let _ = app.emit("flush-document", ());
                let _ = app.emit_to("search", "search-presented", ());
            }
            desktop::show_panel(&app, &action)
        }
        "about" => {
            desktop::show_panel(&app, &action)?;
            tray_menu::acknowledge_update(&app);
            Ok(())
        }
        "quit" => {
            let _ = app.emit("flush-document", ());
            std::thread::spawn(move || {
                std::thread::sleep(Duration::from_millis(650));
                app.exit(0);
            });
            Ok(())
        }
        _ => Err("未知操作".into()),
    }
}

#[tauri::command]
async fn open_tray_note(app: AppHandle, id: String) -> Result<()> {
    let note = app.state::<Store>().update(|data| {
        let note = data.note_mut(&id)?;
        if note.archived_at.is_some() {
            return Err("便签已归档".into());
        }
        note.hidden = false;
        note.last_used = now();
        Ok(note.clone())
    })?;
    if note.edge.is_some() {
        expand_note(app, id).await
    } else {
        desktop::show(&app, &note, true)
    }
}

fn dispatch(app: &AppHandle, action: &str) {
    let app = app.clone();
    let action = action.to_owned();
    tauri::async_runtime::spawn(async move {
        if let Err(error) = app_action(app.clone(), action).await {
            let _ = app.emit("app-error", error);
        }
    });
}

fn alarms(app: &AppHandle) -> Result<()> {
    let store = app.state::<Store>();
    let time = now();
    let due = |note: &Note| {
        note.archived_at.is_none()
            && !note.reminder_fired
            && note.reminder_at.is_some_and(|at| at <= time)
    };
    if !store.read(|data| data.notes.iter().any(due)) {
        return Ok(());
    }
    let notes = store.update(|data| {
        Ok(data
            .notes
            .iter_mut()
            .filter(|note| due(note))
            .map(|note| {
                note.reminder_fired = true;
                note.hidden = false;
                note.clone()
            })
            .collect::<Vec<_>>())
    })?;
    for note in notes {
        let _ = desktop::show(app, &note, true);
        if note.edge.is_some() {
            let app = app.clone();
            let id = note.id.clone();
            tauri::async_runtime::spawn(async move {
                let _ = expand_note(app, id).await;
            });
        }
        if let Some(window) = desktop::window_for(app, &note.id) {
            let _ = window.request_user_attention(Some(tauri::UserAttentionType::Informational));
        }
        let preview: String = note.preview.chars().take(110).collect();
        let _ = app
            .notification()
            .builder()
            .title("DNote 便签提醒")
            .body(if preview.is_empty() {
                "你的便签提醒时间到了。".to_string()
            } else {
                preview
            })
            .show();
    }
    desktop_changed(app);
    Ok(())
}

fn start(app: &AppHandle) -> Result<()> {
    let mut notes = app.state::<Store>().read(|data| {
        data.notes
            .iter()
            .filter(|note| note.archived_at.is_none())
            .cloned()
            .collect::<Vec<_>>()
    });
    if notes.is_empty() && app.state::<Store>().read(|data| data.notes.is_empty()) {
        return add_note(app);
    }
    notes.sort_by_key(|note| note.last_used);
    if !notes.is_empty() && notes.iter().all(|note| note.hidden) {
        let id = notes.last().unwrap().id.clone();
        let note = app.state::<Store>().update(|data| {
            let note = data.note_mut(&id)?;
            note.hidden = false;
            Ok(note.clone())
        })?;
        notes = vec![note];
    }
    let mut visible = notes.iter().filter(|note| !note.hidden).peekable();
    while let Some(note) = visible.next() {
        desktop::show(app, note, visible.peek().is_none())?;
    }
    Ok(())
}

fn main() {
    let app = tauri::Builder::default()
        .plugin(tauri_plugin_single_instance::init(|app, _, _| {
            if overview(app.clone()).active == 0 {
                dispatch(app, "new");
            } else {
                dispatch(app, "show");
            }
        }))
        .plugin(tauri_plugin_notification::init())
        .plugin(tauri_plugin_updater::Builder::new().build())
        .plugin(tauri_plugin_opener::init())
        .plugin(
            tauri_plugin_global_shortcut::Builder::new()
                .with_handler(|app, shortcut, event| {
                    if event.state == ShortcutState::Pressed && !shortcut_capture::active() {
                        let index = app
                            .state::<Shortcuts>()
                            .0
                            .lock()
                            .unwrap()
                            .iter()
                            .find_map(|(index, key)| (key == shortcut).then_some(*index));
                        if let Some(index) = index {
                            dispatch(app, ACTIONS[index]);
                        }
                    }
                })
                .build(),
        )
        .manage(Shortcuts::default())
        .manage(desktop::Desktop::default())
        .register_uri_scheme_protocol("attachment", |context, request| {
            let store = context.app_handle().state::<Store>();
            let root = store.root.read().unwrap();
            if let Some((path, kind)) = store::attachment_path(&root, request.uri().path()) {
                if let Ok(bytes) = fs::read(path) {
                    return Response::builder()
                        .header("Content-Type", kind)
                        .header("X-Content-Type-Options", "nosniff")
                        .body(bytes)
                        .unwrap();
                }
            }
            Response::builder().status(404).body(Vec::new()).unwrap()
        })
        .setup(|app| {
            let root = app.path().app_local_data_dir()?;
            app.manage(Store::open(root).map_err(std::io::Error::other)?);
            let shortcuts = app
                .state::<Store>()
                .read(|data| data.preferences.shortcuts.clone());
            let _ = apply_shortcuts(app.handle(), &shortcuts, &[]);
            tray_menu::install(app.handle())?;
            tray_menu::check_for_update(app.handle());
            if let Err(error) = desktop::create_delete_zone(app.handle()) {
                eprintln!("无法创建拖动删除区域：{error}");
            }
            start(app.handle()).map_err(std::io::Error::other)?;
            let app = app.handle().clone();
            std::thread::spawn(move || loop {
                std::thread::sleep(Duration::from_millis(450));
                let handle = app.clone();
                if app
                    .run_on_main_thread(move || desktop::sample_windows(&handle))
                    .is_err()
                {
                    break;
                }
                if let Err(error) = alarms(&app) {
                    let _ = app.emit("app-error", error);
                }
            });
            Ok(())
        })
        .on_window_event(|window, event| {
            if let (Some(id), WindowEvent::Focused(true)) =
                (window.label().strip_prefix("note-"), event)
            {
                let _ = window.state::<Store>().update(|data| {
                    data.note_mut(id)?.last_used = now();
                    Ok(())
                });
            }
            if window.label() == "settings" {
                match event {
                    WindowEvent::Destroyed => {
                        let _ = shortcut_capture::stop();
                    }
                    WindowEvent::Focused(focused) => {
                        if let Err(error) = shortcut_capture::focus_changed(*focused) {
                            let _ = window.emit("app-error", error);
                        }
                    }
                    _ => {}
                }
            }
            if let WindowEvent::CloseRequested { api, .. } = event {
                if let Some(id) = window
                    .label()
                    .strip_prefix("note-")
                    .or_else(|| window.label().strip_prefix("dock-"))
                {
                    api.prevent_close();
                    let app = window.app_handle().clone();
                    let _ = app.emit_to(window.label(), "flush-document", ());
                    let id = id.to_owned();
                    tauri::async_runtime::spawn(async move {
                        let _ = note_action(app, id, "hide".into()).await;
                    });
                }
            }
        })
        .invoke_handler(tauri::generate_handler![
            tray_menu::tray_menu_ready,
            tray_menu::present_tray_menu,
            tray_menu::tray_menu_hidden,
            get_note,
            library::search_notes,
            library::notes_archived_between,
            templates::list_templates,
            templates::save_template,
            templates::create_from_template,
            templates::delete_template,
            overview,
            ready,
            note_presented,
            note_hidden,
            desktop::dock_layout,
            desktop::dock_ready,
            desktop::dock_preview,
            desktop::dock_preview_content,
            desktop::dock_preview_ready,
            desktop::dock_preview_hidden,
            desktop::delete_zone_ready,
            save_document,
            change_note,
            start_note_drag,
            expand_note,
            note_action,
            app_action,
            open_tray_note,
            add_image,
            clipboard_image,
            clipboard::create_clipboard_note,
            clipboard::notify_clipboard_error,
            open_link,
            open_data_folder,
            choose_data_folder,
            startup_enabled,
            set_startup_enabled,
            default_note_font,
            completion_stamp,
            shortcut_capture::set_shortcut_capture,
            set_preferences,
            fonts::local_fonts
        ])
        .build(tauri::generate_context!())
        .expect("无法启动 DNote 便签");
    app.run(|_, event| {
        if let RunEvent::ExitRequested {
            code: None, api, ..
        } = event
        {
            api.prevent_exit();
        }
    });
}

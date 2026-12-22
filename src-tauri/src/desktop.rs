use std::{
    collections::BTreeMap,
    sync::{
        atomic::{AtomicBool, Ordering},
        Mutex,
    },
    time::Duration,
};

use tauri::{
    AppHandle, Emitter, EventTarget, Manager, Monitor, PhysicalPosition, PhysicalRect,
    PhysicalSize, WebviewUrl, WebviewWindow, WebviewWindowBuilder,
};

use crate::store::{err, Bounds, Edge, Note, Result, Store};

const WIDTH: f64 = 380.0;
const HEIGHT: f64 = 276.0;
const MIN_WIDTH: f64 = 236.0;
const MIN_HEIGHT: f64 = 176.0;
const TOP_RAIL_HEIGHT: f64 = 28.0;
const TOP_TAB_WIDTH: f64 = 28.0;
// The side rail includes 4 logical pixels of border and padding on each side.
const SIDE_RAIL_WIDTH: f64 = 25.0;
const SIDE_TAB_HEIGHT: f64 = 32.0;
const DELETE_ZONE: &str = "delete-zone";
const DELETE_ZONE_WIDTH: f64 = 960.0;
const DELETE_ZONE_HEIGHT: f64 = 176.0;
const DELETE_ZONE_HIT_WIDTH: f64 = 480.0;

#[derive(Default)]
pub struct Desktop {
    taskbar_window: Mutex<Option<String>>,
    dragging: Mutex<Option<String>>,
    delete_zone_ready: AtomicBool,
    docks: Mutex<BTreeMap<String, DockPlacement>>,
    presenting: Mutex<BTreeMap<String, (Edge, Option<Bounds>)>>,
    preview: Mutex<Option<(String, DockPreview)>>,
}

pub fn window_for(app: &AppHandle, id: &str) -> Option<WebviewWindow> {
    app.get_webview_window(&format!("note-{id}"))
}

pub fn emit_note(window: &WebviewWindow, note: &Note) -> Result<()> {
    window
        .emit_to(
            EventTarget::webview_window(window.label()),
            "note-state",
            note,
        )
        .map_err(err)
}

pub fn hide_if_requested(app: &AppHandle, window: &WebviewWindow, id: &str) -> Result<()> {
    let hidden = app
        .state::<Store>()
        .read(|data| data.note(id).is_ok_and(|note| note.hidden));
    if hidden {
        window.hide().map_err(err)?;
    }
    Ok(())
}

pub fn request_hide(window: &WebviewWindow, id: &str) -> Result<()> {
    if !window.is_visible().unwrap_or(false) || window.is_minimized().unwrap_or(false) {
        return window.hide().map_err(err);
    }
    window
        .emit_to(
            EventTarget::webview_window(window.label()),
            "note-will-hide",
            (),
        )
        .map_err(err)?;
    let window = window.clone();
    let id = id.to_owned();
    std::thread::spawn(move || {
        std::thread::sleep(Duration::from_millis(240));
        let app = window.app_handle().clone();
        let _ = app.run_on_main_thread(move || {
            let _ = hide_if_requested(window.app_handle(), &window, &id);
        });
    });
    Ok(())
}

fn intersect(bounds: Bounds, monitor: &Monitor) -> bool {
    let area = monitor.work_area();
    let scale = monitor.scale_factor();
    let right = bounds.x as f64 + bounds.width * scale;
    bounds.x < area.position.x + area.size.width as i32 - 40
        && right > area.position.x as f64 + 40.0
        && bounds.y >= area.position.y - 8
        && bounds.y < area.position.y + area.size.height as i32 - 40
}

fn default_bounds(app: &AppHandle) -> Bounds {
    let mut bounds = Bounds {
        x: 120,
        y: 100,
        width: WIDTH,
        height: HEIGHT,
    };
    if let Some(monitor) = app
        .cursor_position()
        .ok()
        .and_then(|pos| app.monitor_from_point(pos.x, pos.y).ok().flatten())
        .or_else(|| app.primary_monitor().ok().flatten())
    {
        let area = monitor.work_area();
        let offset = (app
            .webview_windows()
            .keys()
            .filter(|key| key.starts_with("note-"))
            .count()
            % 8) as i32
            * 24;
        bounds.x = area.position.x
            + ((area.size.width as f64 - WIDTH * monitor.scale_factor()) / 2.0).max(0.0) as i32
            + offset;
        bounds.y = area.position.y
            + ((area.size.height as f64 - HEIGHT * monitor.scale_factor()) / 2.0).max(0.0) as i32
            + offset;
    }
    bounds
}

pub fn bounds_of(window: &WebviewWindow) -> Option<Bounds> {
    let position = window.outer_position().ok()?;
    let size = window
        .inner_size()
        .ok()?
        .to_logical::<f64>(window.scale_factor().ok()?);
    Some(Bounds {
        x: position.x,
        y: position.y,
        width: size.width,
        height: size.height,
    })
}

pub fn show(app: &AppHandle, note: &Note, focus: bool) -> Result<()> {
    if note.edge.is_some() {
        refresh_docks(app);
        return Ok(());
    }
    if let Some(window) = window_for(app, &note.id) {
        let animate = !window.is_visible().unwrap_or(false)
            && !app
                .state::<Desktop>()
                .presenting
                .lock()
                .unwrap()
                .contains_key(&note.id);
        if window.is_minimized().unwrap_or(false) {
            window.unminimize().map_err(err)?;
        }
        keep_reachable(&window);
        follow_window(&window);
        window.show().map_err(err)?;
        if animate {
            let _ = window.emit_to(
                EventTarget::webview_window(window.label()),
                "note-shown",
                (),
            );
        }
        if focus {
            let _ = window.set_focus();
        }
        let _ = emit_note(&window, note);
        return Ok(());
    }
    let bounds = note
        .bounds
        .filter(|bounds| {
            app.available_monitors()
                .is_ok_and(|monitors| monitors.iter().any(|monitor| intersect(*bounds, monitor)))
        })
        .unwrap_or_else(|| default_bounds(app));
    let window = WebviewWindowBuilder::new(
        app,
        format!("note-{}", note.id),
        WebviewUrl::App("index.html".into()),
    )
    .title(note_title(note.summary()))
    .inner_size(bounds.width, bounds.height)
    .min_inner_size(MIN_WIDTH, MIN_HEIGHT)
    .decorations(false)
    .transparent(true)
    .shadow(false)
    .visible(false)
    .focused(false)
    .skip_taskbar(true)
    .always_on_top(note.pinned)
    .maximizable(false)
    .drag_and_drop(false)
    .initialization_script(format!("globalThis.dstickyFocus = {focus}"))
    .build()
    .map_err(err)?;
    window
        .set_position(PhysicalPosition::new(bounds.x, bounds.y))
        .map_err(err)?;
    follow_window(&window);
    Ok(())
}

pub fn note_title(preview: &str) -> String {
    let preview = preview.trim();
    if preview.is_empty() {
        return "DNote 便签".into();
    }
    let mut title: String = preview.chars().take(45).collect();
    if preview.chars().nth(45).is_some() {
        title.push('…');
    }
    format!("{title} · DNote 便签")
}

pub fn show_panel(app: &AppHandle, label: &str) -> Result<()> {
    if let Some(window) = app.get_webview_window(label) {
        if label == "search" {
            move_to_current_desktop(&window);
        }
        window.show().map_err(err)?;
        let _ = window.set_focus();
        return Ok(());
    }
    let (title, width, height) = match label {
        "settings" => ("偏好设置", 510.0, 354.0),
        "archive" => ("已归档的便签", 510.0, 384.0),
        "search" => ("搜索便签", 480.0, 440.0),
        "templates" => ("从模板新建", 430.0, 375.0),
        "today" => ("今日便签墙", 510.0, 432.0),
        _ => ("关于 DNote 便签", 420.0, 200.0),
    };
    WebviewWindowBuilder::new(app, label, WebviewUrl::App("index.html".into()))
        .title(title)
        .inner_size(width, height)
        .min_inner_size(310.0, if label == "about" { 200.0 } else { 220.0 })
        .skip_taskbar(true)
        .always_on_top(matches!(label, "search" | "templates" | "today"))
        .decorations(false)
        .transparent(true)
        .shadow(false)
        .center()
        .build()
        .map_err(err)?;
    Ok(())
}

pub fn undo_popup(app: &AppHandle, id: &str, bounds: Option<Bounds>) -> Result<()> {
    let label = format!("undo-{id}");
    let window = WebviewWindowBuilder::new(app, label, WebviewUrl::App("index.html".into()))
        .title("已归档")
        .inner_size(216.0, 46.0)
        .decorations(false)
        .transparent(true)
        .shadow(false)
        .resizable(false)
        .skip_taskbar(true)
        .always_on_top(true)
        .focused(false)
        .visible(false)
        .build()
        .map_err(err)?;
    let bounds = bounds.unwrap_or_else(|| default_bounds(app));
    window
        .set_position(PhysicalPosition::new(bounds.x, bounds.y))
        .map_err(err)?;
    std::thread::spawn(move || {
        std::thread::sleep(std::time::Duration::from_secs(5));
        let _ = window.close();
    });
    Ok(())
}

#[derive(Clone, PartialEq, serde::Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DockedNote {
    pub id: String,
    color: crate::store::Color,
    custom_color: Option<String>,
    preview: String,
    tasks: crate::store::TaskProgress,
}

#[derive(Clone, serde::Serialize)]
pub struct DockPreview {
    note: DockedNote,
    edge: Edge,
}

#[derive(Clone, PartialEq, serde::Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DockGroup {
    edge: Edge,
    tab_length: f64,
    notes: Vec<DockedNote>,
}

struct DockPlacement {
    group: DockGroup,
    position: PhysicalPosition<i32>,
    size: PhysicalSize<u32>,
    monitor: Monitor,
}

impl DockPlacement {
    fn matches_window(&self, window: &WebviewWindow) -> Result<bool> {
        Ok(window.outer_position().map_err(err)? == self.position
            && window.inner_size().map_err(err)? == self.size
            && window.scale_factor().map_err(err)? == self.monitor.scale_factor())
    }
}

#[tauri::command]
pub fn dock_layout(window: WebviewWindow) -> Option<DockGroup> {
    window
        .state::<Desktop>()
        .docks
        .lock()
        .unwrap()
        .get(window.label())
        .map(|placement| placement.group.clone())
}

#[tauri::command]
pub fn dock_ready(window: WebviewWindow) -> Result<()> {
    let Some(group) = dock_layout(window.clone()) else {
        return Ok(());
    };
    follow_window(&window);
    window.show().map_err(err)?;
    let store = window.state::<Store>();
    for member in group.notes {
        if store.read(|data| data.note(&member.id).is_ok_and(|note| note.edge.is_some())) {
            if let Some(editor) = window_for(window.app_handle(), &member.id) {
                editor.hide().map_err(err)?;
            }
        }
    }
    Ok(())
}

#[tauri::command]
pub fn dock_preview_content(window: WebviewWindow) -> Option<DockPreview> {
    let desktop = window.state::<Desktop>();
    let note = desktop
        .preview
        .lock()
        .unwrap()
        .as_ref()
        .map(|(_, note)| note.clone());
    note
}

#[tauri::command]
pub async fn dock_preview(
    window: WebviewWindow,
    id: Option<String>,
    center: Option<[f64; 2]>,
) -> Result<()> {
    let app = window.app_handle().clone();
    let (send, mut receive) = tauri::async_runtime::channel(1);
    app.run_on_main_thread(move || {
        let _ = send.try_send(update_preview(window, id, center));
    })
    .map_err(err)?;
    receive
        .recv()
        .await
        .ok_or_else(|| "无法更新便签预览".to_owned())?
}

fn update_preview(
    window: WebviewWindow,
    id: Option<String>,
    center: Option<[f64; 2]>,
) -> Result<()> {
    const LABEL: &str = "dock-preview";
    let app = window.app_handle().clone();
    let desktop = app.state::<Desktop>();
    let (Some(id), Some([x, y])) = (id, center) else {
        let mut preview = desktop.preview.lock().unwrap();
        if preview
            .as_ref()
            .is_some_and(|(owner, _)| owner == window.label())
        {
            *preview = None;
            drop(preview);
            if let Some(window) = app.get_webview_window(LABEL) {
                window
                    .emit_to(
                        EventTarget::webview_window(LABEL),
                        "dock-preview-content",
                        Option::<DockPreview>::None,
                    )
                    .map_err(err)?;
            }
        }
        return Ok(());
    };
    let Some(group) = dock_layout(window.clone()) else {
        return Ok(());
    };
    let Some(note) = group.notes.into_iter().find(|note| note.id == id) else {
        return Ok(());
    };
    let (preview_width, preview_height) = if note.tasks.total > 0 {
        (236.0, 84.0)
    } else {
        (208.0, 58.0)
    };
    let Some(monitor) = window.current_monitor().map_err(err)? else {
        return Ok(());
    };
    let area = monitor.work_area();
    let origin = window.outer_position().map_err(err)?;
    let size = window.outer_size().map_err(err)?;
    let scale = monitor.scale_factor();
    let gap = (8.0 * scale).round() as i32;
    let width = (preview_width * scale).round() as i32;
    let height = (preview_height * scale).round() as i32;
    let rail_scale = window.scale_factor().map_err(err)?;
    let center_x = origin.x + (x * rail_scale).round() as i32;
    let center_y = origin.y + (y * rail_scale).round() as i32;
    let (x, y) = match group.edge {
        Edge::Left => (origin.x + size.width as i32 + gap, center_y - height / 2),
        Edge::Right => (origin.x - width - gap, center_y - height / 2),
        Edge::Top => (center_x - width / 2, origin.y + size.height as i32 + gap),
    };
    let x = x.clamp(
        area.position.x,
        (area.position.x + area.size.width as i32 - width).max(area.position.x),
    );
    let y = y.clamp(
        area.position.y,
        (area.position.y + area.size.height as i32 - height).max(area.position.y),
    );
    let content = DockPreview {
        note,
        edge: group.edge,
    };
    let position = PhysicalPosition::new(x, y);
    let size = PhysicalSize::new(width as u32, height as u32);
    *desktop.preview.lock().unwrap() = Some((window.label().into(), content.clone()));

    if let Some(preview) = app.get_webview_window(LABEL) {
        set_dock_bounds(&preview, position, size, scale)?;
        preview
            .emit_to(
                EventTarget::webview_window(LABEL),
                "dock-preview-content",
                Some(content),
            )
            .map_err(err)?;
    } else {
        let preview = WebviewWindowBuilder::new(&app, LABEL, WebviewUrl::App("index.html".into()))
            .title("便签预览")
            .inner_size(preview_width, preview_height)
            .decorations(false)
            .transparent(true)
            .shadow(false)
            .resizable(false)
            .skip_taskbar(true)
            .maximizable(false)
            .minimizable(false)
            .focusable(false)
            .always_on_top(true)
            .visible(false)
            .build()
            .map_err(err)?;
        preview.set_ignore_cursor_events(true).map_err(err)?;
        set_dock_bounds(&preview, position, size, scale)?;
    }
    Ok(())
}

#[tauri::command]
pub fn dock_preview_ready(window: WebviewWindow) -> Result<()> {
    if window.label() == "dock-preview" && dock_preview_content(window.clone()).is_some() {
        window.show().map_err(err)?;
    }
    Ok(())
}

#[tauri::command]
pub fn dock_preview_hidden(window: WebviewWindow) -> Result<()> {
    if window.label() == "dock-preview" && dock_preview_content(window.clone()).is_none() {
        window.hide().map_err(err)?;
    }
    Ok(())
}

pub fn refresh_docks(app: &AppHandle) {
    let handle = app.clone();
    let _ = app.run_on_main_thread(move || {
        if let Err(error) = sync_docks(&handle) {
            let _ = handle.emit("app-error", error);
        }
    });
}

fn dock_placements(app: &AppHandle) -> Result<BTreeMap<String, DockPlacement>> {
    let desktop = app.state::<Desktop>();
    let presenting = desktop.presenting.lock().unwrap().clone();
    let store = app.state::<Store>();
    let entries = store.read(|data| {
        data.notes
            .iter()
            .filter(|note| !note.hidden && note.archived_at.is_none())
            .filter_map(|note| {
                let (edge, bounds) = note
                    .edge
                    .map(|edge| (edge, note.bounds))
                    .or_else(|| presenting.get(&note.id).copied())?;
                Some((
                    edge,
                    bounds,
                    DockedNote {
                        id: note.id.clone(),
                        color: note.color,
                        custom_color: note.custom_color.clone(),
                        preview: note.summary().into(),
                        tasks: crate::store::task_progress(&note.doc),
                    },
                ))
            })
            .collect::<Vec<_>>()
    });
    let monitors = app.available_monitors().map_err(err)?;
    let primary = app.primary_monitor().map_err(err)?;
    let mut groups: BTreeMap<String, (Monitor, DockGroup)> = BTreeMap::new();
    for (edge, bounds, entry) in entries {
        let monitor = bounds
            .and_then(|bounds| monitors.iter().find(|monitor| on_monitor(bounds, monitor)))
            .or(primary.as_ref())
            .or(monitors.first());
        let Some(monitor) = monitor else { continue };
        let position = monitor.position();
        let edge_name = match edge {
            Edge::Left => "left",
            Edge::Right => "right",
            Edge::Top => "top",
        };
        let label = format!("dock-{edge_name}-{}-{}", position.x, position.y);
        let (_, group) = groups.entry(label).or_insert_with(|| {
            (
                monitor.clone(),
                DockGroup {
                    edge,
                    tab_length: if edge == Edge::Top {
                        TOP_TAB_WIDTH
                    } else {
                        SIDE_TAB_HEIGHT
                    },
                    notes: Vec::new(),
                },
            )
        });
        group.notes.push(entry);
    }
    Ok(groups
        .into_iter()
        .map(|(label, (monitor, group))| {
            let (position, size) = dock_bounds(
                group.edge,
                group.tab_length,
                group.notes.len(),
                monitor.work_area(),
                monitor.scale_factor(),
            );
            (
                label,
                DockPlacement {
                    group,
                    position,
                    size,
                    monitor,
                },
            )
        })
        .collect())
}

fn dock_bounds(
    edge: Edge,
    tab_length: f64,
    count: usize,
    area: &PhysicalRect<i32, u32>,
    scale: f64,
) -> (PhysicalPosition<i32>, PhysicalSize<u32>) {
    let available = if edge == Edge::Top {
        area.size.width
    } else {
        area.size.height
    };
    let length = (8.0 + count as f64 * (tab_length + 3.0) - 3.0)
        .min((available as f64 / scale - 20.0).max(tab_length + 8.0));
    let length = (length * scale).ceil() as u32;
    let thickness = if edge == Edge::Top {
        TOP_RAIL_HEIGHT
    } else {
        SIDE_RAIL_WIDTH
    };
    let thickness = (thickness * scale).round() as u32;
    let center = (available.saturating_sub(length) / 2) as i32;
    match edge {
        Edge::Top => (
            PhysicalPosition::new(area.position.x + center, area.position.y + 2),
            PhysicalSize::new(length, thickness),
        ),
        Edge::Left => (
            PhysicalPosition::new(area.position.x + 2, area.position.y + center),
            PhysicalSize::new(thickness, length),
        ),
        Edge::Right => (
            PhysicalPosition::new(
                area.position.x + area.size.width as i32 - thickness as i32 - 2,
                area.position.y + center,
            ),
            PhysicalSize::new(thickness, length),
        ),
    }
}

fn sync_docks(app: &AppHandle) -> Result<()> {
    let placements = dock_placements(app)?;
    let desktop = app.state::<Desktop>();
    let removed: Vec<_> = desktop
        .docks
        .lock()
        .unwrap()
        .keys()
        .filter(|label| !placements.contains_key(*label))
        .cloned()
        .collect();
    for label in removed {
        desktop.docks.lock().unwrap().remove(&label);
        if let Some(window) = app.get_webview_window(&label) {
            update_preview(window.clone(), None, None)?;
            window.hide().map_err(err)?;
        }
    }
    for (label, placement) in placements {
        let scale = placement.monitor.scale_factor();
        let window = if let Some(window) = app.get_webview_window(&label) {
            window
        } else {
            let size = placement.size.to_logical::<f64>(scale);
            WebviewWindowBuilder::new(app, &label, WebviewUrl::App("index.html".into()))
                .title("DNote 便签 · 收纳")
                .inner_size(size.width, size.height)
                .decorations(false)
                .transparent(true)
                .shadow(false)
                .resizable(false)
                .maximizable(false)
                .minimizable(false)
                .skip_taskbar(true)
                .always_on_top(true)
                .focused(false)
                .visible(false)
                .build()
                .map_err(err)?
        };
        if !placement.matches_window(&window)? {
            update_preview(window.clone(), None, None)?;
            set_dock_bounds(&window, placement.position, placement.size, scale)?;
        }
        let group = placement.group.clone();
        let previous = desktop
            .docks
            .lock()
            .unwrap()
            .insert(label.clone(), placement);
        if previous.is_none_or(|previous| previous.group != group) {
            window
                .emit_to(EventTarget::webview_window(&label), "dock-layout", group)
                .map_err(err)?;
        }
    }
    Ok(())
}

pub fn start_presentation(app: &AppHandle, note: &Note, edge: Edge) {
    app.state::<Desktop>()
        .presenting
        .lock()
        .unwrap()
        .insert(note.id.clone(), (edge, note.bounds));
}

pub fn finish_presentation(app: &AppHandle, id: &str) {
    if app
        .state::<Desktop>()
        .presenting
        .lock()
        .unwrap()
        .remove(id)
        .is_some()
    {
        refresh_docks(app);
    }
}

pub fn expanded_bounds(app: &AppHandle, note: &Note) -> Bounds {
    let bounds = note.bounds.unwrap_or_else(|| default_bounds(app));
    let monitor = app
        .monitor_from_point(bounds.x as f64, bounds.y as f64)
        .ok()
        .flatten()
        .or_else(|| app.primary_monitor().ok().flatten());
    let (mut x, mut y) = (bounds.x, bounds.y);
    if let Some(monitor) = monitor {
        let area = monitor.work_area();
        let inset = (20.0 * monitor.scale_factor()).round() as i32;
        let right = area.position.x + area.size.width as i32
            - (bounds.width * monitor.scale_factor()) as i32
            - inset;
        x = match note.edge {
            Some(Edge::Left) => area.position.x + inset,
            Some(Edge::Right) => right.max(area.position.x),
            _ => bounds.x.clamp(area.position.x, right.max(area.position.x)),
        };
        let bottom = area.position.y + area.size.height as i32;
        let top = area.position.y
            + if note.edge == Some(Edge::Top) {
                inset
            } else {
                0
            };
        y = y.clamp(
            top,
            (bottom - (bounds.height * monitor.scale_factor()) as i32).max(top),
        );
    }
    Bounds { x, y, ..bounds }
}

#[cfg(windows)]
fn set_window_bounds(
    window: &WebviewWindow,
    x: i32,
    y: i32,
    width: f64,
    height: f64,
    scale: f64,
) -> Result<()> {
    set_physical_window_bounds(
        window,
        PhysicalPosition::new(x, y),
        tauri::LogicalSize::new(width, height).to_physical(scale),
        false,
    )
}

#[cfg(windows)]
fn set_dock_bounds(
    window: &WebviewWindow,
    position: PhysicalPosition<i32>,
    size: PhysicalSize<u32>,
    scale: f64,
) -> Result<()> {
    let dpi_changes = window.scale_factor().map_err(err)? != scale
        && window.outer_position().map_err(err)? != position;
    set_physical_window_bounds(window, position, size, dpi_changes)
}

#[cfg(windows)]
fn set_physical_window_bounds(
    window: &WebviewWindow,
    position: PhysicalPosition<i32>,
    size: PhysicalSize<u32>,
    move_first: bool,
) -> Result<()> {
    use windows::Win32::{
        Foundation::HWND,
        UI::WindowsAndMessaging::{
            SetWindowPos, SWP_NOACTIVATE, SWP_NOOWNERZORDER, SWP_NOSIZE, SWP_NOZORDER,
        },
    };
    let hwnd = HWND(window.hwnd().map_err(err)?.0);
    let flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER;
    let PhysicalPosition { x, y } = position;
    unsafe {
        // A cross-DPI move can synchronously apply the WM_DPICHANGED suggested rectangle.
        // Let that finish before setting the final size in the destination monitor's pixels.
        if move_first {
            SetWindowPos(hwnd, None, x, y, 0, 0, flags | SWP_NOSIZE).map_err(err)?;
        }
        SetWindowPos(
            hwnd,
            None,
            x,
            y,
            size.width as i32,
            size.height as i32,
            flags,
        )
    }
    .map_err(err)
}

#[cfg(not(windows))]
fn set_dock_bounds(
    window: &WebviewWindow,
    position: PhysicalPosition<i32>,
    size: PhysicalSize<u32>,
    _scale: f64,
) -> Result<()> {
    window.set_position(position).map_err(err)?;
    window.set_size(size).map_err(err)
}

#[cfg(not(windows))]
fn set_window_bounds(
    window: &WebviewWindow,
    x: i32,
    y: i32,
    width: f64,
    height: f64,
    _scale: f64,
) -> Result<()> {
    window
        .set_size(tauri::LogicalSize::new(width, height))
        .map_err(err)?;
    window
        .set_position(PhysicalPosition::new(x, y))
        .map_err(err)
}

fn keep_reachable(window: &WebviewWindow) {
    if let (Some(bounds), Ok(monitors)) = (bounds_of(window), window.available_monitors()) {
        if !monitors.is_empty() && !monitors.iter().any(|monitor| intersect(bounds, monitor)) {
            let bounds = default_bounds(window.app_handle());
            let _ = window.set_position(PhysicalPosition::new(bounds.x, bounds.y));
        }
    }
}

pub fn create_delete_zone(app: &AppHandle) -> Result<()> {
    WebviewWindowBuilder::new(app, DELETE_ZONE, WebviewUrl::App("index.html".into()))
        .title("拖动删除便签")
        .inner_size(DELETE_ZONE_WIDTH, DELETE_ZONE_HEIGHT)
        .decorations(false)
        .transparent(true)
        .shadow(false)
        .visible(false)
        .focused(false)
        .focusable(false)
        .skip_taskbar(true)
        .always_on_top(true)
        .resizable(false)
        .drag_and_drop(false)
        .build()
        .map_err(err)?
        .set_ignore_cursor_events(true)
        .map_err(err)
}

#[tauri::command]
pub fn delete_zone_ready(window: WebviewWindow) {
    if window.label() == DELETE_ZONE {
        window
            .state::<Desktop>()
            .delete_zone_ready
            .store(true, Ordering::Relaxed);
    }
}

#[derive(Clone, Copy, PartialEq)]
struct DeleteZone {
    position: PhysicalPosition<i32>,
    width: f64,
    scale: f64,
    hovered: bool,
}

impl DeleteZone {
    fn at(monitors: &[Monitor], point: PhysicalPosition<i32>) -> Option<Self> {
        let monitor = monitors.iter().find(|monitor| {
            let origin = monitor.position();
            let size = monitor.size();
            point.x >= origin.x
                && point.x < origin.x + size.width as i32
                && point.y >= origin.y
                && point.y < origin.y + size.height as i32
        })?;
        let area = monitor.work_area();
        let scale = monitor.scale_factor();
        let width = (area.size.width as f64 / scale).min(DELETE_ZONE_WIDTH);
        let left =
            area.position.x + ((area.size.width as f64 - width * scale) / 2.0).round() as i32;
        let bottom = area.position.y + area.size.height as i32;
        Some(Self {
            position: PhysicalPosition::new(
                left,
                bottom - (DELETE_ZONE_HEIGHT * scale).round() as i32,
            ),
            width,
            scale,
            hovered: false,
        })
    }

    fn place_note(&mut self, position: &mut PhysicalPosition<i32>, bounds: Bounds) {
        let desktop_bottom = self.position.y + (DELETE_ZONE_HEIGHT * self.scale).round() as i32;
        let note_height = (bounds.height * self.scale).round() as i32;
        let note_center = position.x as f64 + bounds.width * self.scale / 2.0;
        let zone_center = self.position.x as f64 + self.width * self.scale / 2.0;
        let hit_radius = self.width.min(DELETE_ZONE_HIT_WIDTH) * self.scale / 2.0;
        self.hovered = position.y + note_height >= desktop_bottom
            && (note_center - zone_center).abs() <= hit_radius;
        position.y = position.y.min(desktop_bottom - note_height);
    }

    fn show(self, window: &WebviewWindow, previous: Option<Self>) -> Result<()> {
        if previous.is_none_or(|zone| {
            zone.position != self.position || zone.scale != self.scale || zone.width != self.width
        }) {
            move_to_current_desktop(window);
            set_window_bounds(
                window,
                self.position.x,
                self.position.y,
                self.width,
                DELETE_ZONE_HEIGHT,
                self.scale,
            )?;
        }
        window
            .emit_to(
                EventTarget::webview_window(DELETE_ZONE),
                "delete-zone-hover",
                self.hovered,
            )
            .map_err(err)?;
        window.show().map_err(err)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn side_dock_keeps_its_logical_width_and_fits_both_tabs_at_each_scale() {
        let area = PhysicalRect {
            position: PhysicalPosition::new(-1920, 80),
            size: PhysicalSize::new(1920, 1040),
        };
        for (scale, width, height) in [(1.0, 25, 75), (1.25, 31, 94), (1.5, 38, 113)] {
            let (left, size) = dock_bounds(Edge::Left, SIDE_TAB_HEIGHT, 2, &area, scale);
            let (right, right_size) = dock_bounds(Edge::Right, SIDE_TAB_HEIGHT, 2, &area, scale);
            assert_eq!(size, PhysicalSize::new(width, height));
            assert_eq!(right_size, size);
            assert_eq!(left.x, -1918);
            assert_eq!(right.x + width as i32, -2);
            assert_eq!(left.y, 80 + (1040 - height as i32) / 2);
            assert_eq!(right.y, left.y);
        }
    }

    #[test]
    fn top_dock_with_many_tabs_stays_inside_the_monitor_work_area() {
        let area = PhysicalRect {
            position: PhysicalPosition::new(1920, -1024),
            size: PhysicalSize::new(1280, 984),
        };
        let (position, size) = dock_bounds(Edge::Top, TOP_TAB_WIDTH, 100, &area, 1.5);
        assert_eq!(size, PhysicalSize::new(1250, 42));
        assert_eq!(position, PhysicalPosition::new(1935, -1022));
    }

    #[test]
    fn delete_zone_checks_the_note_bottom_and_horizontal_center() {
        let mut zone = DeleteZone {
            position: PhysicalPosition::new(0, 936),
            width: DELETE_ZONE_WIDTH,
            scale: 1.5,
            hovered: false,
        };
        let bounds = Bounds {
            x: 0,
            y: 0,
            width: 380.0,
            height: 276.0,
        };
        let mut before_contact = PhysicalPosition::new(435, 785);
        zone.place_note(&mut before_contact, bounds);
        assert!(!zone.hovered);

        let mut at_bottom = PhysicalPosition::new(435, 786);
        zone.place_note(&mut at_bottom, bounds);
        assert!(zone.hovered);

        let mut outside_center = PhysicalPosition::new(850, 810);
        zone.place_note(&mut outside_center, bounds);
        assert!(!zone.hovered);
        assert_eq!(outside_center.y, 786);
    }
}

pub fn begin_drag(window: &WebviewWindow, id: String, offset: PhysicalPosition<i32>) -> Result<()> {
    let app = window.app_handle().clone();
    let desktop = app.state::<Desktop>();
    let mut dragging = desktop.dragging.lock().unwrap();
    if dragging.is_some() || !mouse_down() {
        return Ok(());
    }
    let initial = window.outer_position().map_err(err)?;
    let Some(start) = cursor() else { return Ok(()) };
    let bounds = bounds_of(window);
    *dragging = Some(id.clone());
    drop(dragging);

    let window = window.clone();
    std::thread::spawn(move || {
        let overlay = app
            .state::<Desktop>()
            .delete_zone_ready
            .load(Ordering::Relaxed)
            .then(|| app.get_webview_window(DELETE_ZONE))
            .flatten();
        let monitors = if overlay.is_some() {
            app.available_monitors().unwrap_or_default()
        } else {
            Vec::new()
        };
        let mut zone = None;
        let mut last = initial;
        let mut moved = false;
        loop {
            let Some(point) = cursor() else { break };
            let held = mouse_down();
            if escape_down() {
                let _ = window.set_position(initial);
                break;
            }
            moved |= (point.x - start.x).abs() >= 3
                || (point.y - start.y).abs() >= 3
                || (point.x - offset.x - initial.x).abs() >= 5
                || (point.y - offset.y - initial.y).abs() >= 5;
            let mut next_zone = moved.then(|| DeleteZone::at(&monitors, point)).flatten();
            let mut position = PhysicalPosition::new(point.x - offset.x, point.y - offset.y);
            if let (Some(target), Some(bounds)) = (next_zone.as_mut(), bounds) {
                target.place_note(&mut position, bounds);
            }
            if moved && position != last {
                let _ = window.set_position(position);
                last = position;
            }
            if !held {
                let handle = app.clone();
                let _ = app.run_on_main_thread(move || {
                    let dropped = next_zone.is_some_and(|target| {
                        target.hovered
                            && zone.is_some_and(|previous: DeleteZone| {
                                previous.position == target.position
                            })
                    }) && overlay
                        .as_ref()
                        .is_some_and(|overlay| overlay.is_visible().unwrap_or(false));
                    if let Some(overlay) = overlay {
                        let _ = overlay.hide();
                    }
                    if moved {
                        let requested = dropped
                            && window
                                .emit_to(
                                    EventTarget::webview_window(window.label()),
                                    "note-dropped-for-deletion",
                                    (),
                                )
                                .is_ok();
                        if let Err(error) = if requested {
                            keep_reachable(&window);
                            Ok(())
                        } else {
                            finish_drag(&window, &id, point)
                        } {
                            let _ = window.emit_to(
                                EventTarget::webview_window(window.label()),
                                "app-error",
                                error,
                            );
                        }
                    }
                    *handle.state::<Desktop>().dragging.lock().unwrap() = None;
                });
                return;
            }
            if next_zone != zone {
                if let Some(overlay) = overlay.clone() {
                    let previous = zone;
                    let _ = app.run_on_main_thread(move || {
                        if !next_zone.is_some_and(|target| target.show(&overlay, previous).is_ok())
                        {
                            let _ = overlay.hide();
                        }
                    });
                }
                zone = next_zone;
            }
            std::thread::sleep(Duration::from_millis(12));
        }
        let handle = app.clone();
        let _ = app.run_on_main_thread(move || {
            if let Some(overlay) = overlay {
                let _ = overlay.hide();
            }
            *handle.state::<Desktop>().dragging.lock().unwrap() = None;
        });
    });
    Ok(())
}

fn near_edge(
    app: &AppHandle,
    bounds: Bounds,
    cursor: PhysicalPosition<i32>,
) -> Option<(Monitor, Edge)> {
    let monitor = app
        .monitor_from_point(cursor.x as f64, cursor.y as f64)
        .ok()
        .flatten()?;
    let area = monitor.work_area();
    let scale = monitor.scale_factor();
    let margin = 16.0 * scale;
    let left = area.position.x as f64;
    let right = left + area.size.width as f64;
    let hits_left = cursor.x as f64 - left <= margin || bounds.x as f64 <= left + margin;
    let hits_right = right - cursor.x as f64 <= margin
        || bounds.x as f64 + bounds.width * scale >= right - margin;
    if cursor.y as f64 - area.position.y as f64 <= margin
        || (!hits_left && !hits_right && bounds.y as f64 <= area.position.y as f64 + margin)
    {
        return Some((monitor, Edge::Top));
    }
    let edge = match (hits_left, hits_right) {
        (true, true) if (cursor.x as f64) < (left + right) / 2.0 => Edge::Left,
        (_, true) => Edge::Right,
        (true, false) => Edge::Left,
        (false, false) => return None,
    };
    Some((monitor, edge))
}

fn finish_drag(window: &WebviewWindow, id: &str, cursor: PhysicalPosition<i32>) -> Result<()> {
    let store = window.state::<Store>();
    let Some(mut bounds) = bounds_of(window) else {
        return Ok(());
    };
    let enabled = store.read(|data| data.preferences.dock_at_edges);
    let dock = enabled
        .then(|| near_edge(window.app_handle(), bounds, cursor))
        .flatten();
    let edge = if let Some((monitor, edge)) = dock {
        let area = monitor.work_area();
        let bottom = area.position.y + area.size.height as i32;
        bounds.x = bounds.x.clamp(
            area.position.x,
            area.position.x + area.size.width as i32 - 1,
        );
        bounds.y = bounds.y.clamp(area.position.y, bottom - 1);
        store.update(|data| {
            let note = data.note_mut(id)?;
            note.bounds = Some(bounds);
            note.edge = Some(edge);
            Ok(())
        })?;
        sync_docks(window.app_handle())?;
        return Ok(());
    } else {
        keep_reachable(window);
        bounds = bounds_of(window).unwrap_or(bounds);
        None
    };
    let note = store.update(|data| {
        let note = data.note_mut(id)?;
        note.bounds = Some(bounds);
        note.edge = edge;
        Ok(note.clone())
    })?;
    emit_note(window, &note)
}

fn sync_taskbar(app: &AppHandle, recent: Option<String>) {
    let next = recent
        .and_then(|id| window_for(app, &id))
        .filter(|win| win.is_visible().unwrap_or(false))
        .or_else(|| {
            [
                "settings",
                "archive",
                "search",
                "templates",
                "today",
                "about",
            ]
            .iter()
            .filter_map(|label| app.get_webview_window(label))
            .find(|win| win.is_visible().unwrap_or(false))
        });
    let desktop = app.state::<Desktop>();
    let mut owner = desktop.taskbar_window.lock().unwrap();
    if owner.as_deref() == next.as_ref().map(|win| win.label()) {
        return;
    }
    if let Some(old) = owner
        .as_ref()
        .and_then(|label| app.get_webview_window(label))
    {
        if old.set_skip_taskbar(true).is_err() {
            return;
        }
    }
    *owner = next.and_then(|win| {
        win.set_skip_taskbar(false)
            .ok()
            .map(|_| win.label().to_owned())
    });
}

pub fn sample_windows(app: &AppHandle) {
    let store = app.state::<Store>();
    let (notes, follow, recent) = store.read(|data| {
        let notes = data
            .notes
            .iter()
            .filter(|note| !note.hidden && note.archived_at.is_none())
            .map(|note| (note.id.clone(), note.bounds, note.edge))
            .collect::<Vec<_>>();
        let recent = data
            .notes
            .iter()
            .filter(|n| !n.hidden && n.archived_at.is_none() && n.edge.is_none())
            .max_by_key(|n| n.last_used)
            .map(|n| n.id.clone());
        (notes, data.preferences.follow_desktop, recent)
    });
    sync_taskbar(app, recent);
    let desktop = app.state::<Desktop>();
    let dock_geometry_changed = desktop
        .docks
        .lock()
        .unwrap()
        .iter()
        .any(|(label, placement)| {
            let Some(window) = app.get_webview_window(label) else {
                return true;
            };
            if !placement.matches_window(&window).unwrap_or(false) {
                return true;
            }
            window
                .current_monitor()
                .ok()
                .flatten()
                .is_none_or(|monitor| {
                    let area = monitor.work_area();
                    let previous = placement.monitor.work_area();
                    monitor.position() != placement.monitor.position()
                        || monitor.scale_factor() != placement.monitor.scale_factor()
                        || area.position != previous.position
                        || area.size != previous.size
                })
        });
    if dock_geometry_changed {
        if let Err(error) = sync_docks(app) {
            let _ = app.emit("app-error", error);
        }
    }
    let dragging = desktop.dragging.lock().unwrap().clone();
    let mut updates = Vec::new();
    for (id, last_bounds, edge) in notes {
        if edge.is_some() {
            continue;
        }
        let Some(window) = window_for(app, &id) else {
            continue;
        };
        if dragging.as_ref() == Some(&id) || window.is_minimized().unwrap_or(false) {
            continue;
        }
        if follow {
            follow_window(&window);
        }
        keep_reachable(&window);
        let Some(bounds) = bounds_of(&window) else {
            continue;
        };
        if Some(bounds) != last_bounds {
            updates.push((id, bounds));
        }
    }
    if updates.is_empty() {
        return;
    }
    if let Err(error) = store.update(|data| {
        for (id, bounds) in &updates {
            if let Ok(note) = data.note_mut(id) {
                if note.hidden || note.archived_at.is_some() {
                    continue;
                }
                note.bounds = Some(*bounds);
            }
        }
        Ok(())
    }) {
        let _ = app.emit("app-error", error);
    }
}

fn on_monitor(bounds: Bounds, monitor: &Monitor) -> bool {
    let area = monitor.work_area();
    bounds.x >= area.position.x
        && bounds.x < area.position.x + area.size.width as i32
        && bounds.y >= area.position.y
        && bounds.y < area.position.y + area.size.height as i32
}

#[cfg(windows)]
fn cursor() -> Option<PhysicalPosition<i32>> {
    use windows::Win32::{Foundation::POINT, UI::WindowsAndMessaging::GetCursorPos};
    let mut point = POINT::default();
    unsafe { GetCursorPos(&mut point).ok()? };
    Some(PhysicalPosition::new(point.x, point.y))
}

#[cfg(not(windows))]
fn cursor() -> Option<PhysicalPosition<i32>> {
    None
}

#[cfg(windows)]
fn mouse_down() -> bool {
    use windows::Win32::UI::Input::KeyboardAndMouse::{GetAsyncKeyState, VK_LBUTTON};
    unsafe { GetAsyncKeyState(VK_LBUTTON.0 as i32) < 0 }
}

#[cfg(not(windows))]
fn mouse_down() -> bool {
    false
}

#[cfg(windows)]
fn escape_down() -> bool {
    use windows::Win32::UI::Input::KeyboardAndMouse::{GetAsyncKeyState, VK_ESCAPE};
    unsafe { GetAsyncKeyState(VK_ESCAPE.0 as i32) < 0 }
}

#[cfg(not(windows))]
fn escape_down() -> bool {
    false
}

fn follow_window(window: &WebviewWindow) {
    if window
        .state::<Store>()
        .read(|data| data.preferences.follow_desktop)
    {
        move_to_current_desktop(window);
    }
}

#[cfg(windows)]
fn move_to_current_desktop(window: &WebviewWindow) {
    use windows::Win32::{
        Foundation::HWND,
        System::Com::{CoCreateInstance, CLSCTX_ALL},
        UI::{
            Shell::{IVirtualDesktopManager, VirtualDesktopManager},
            WindowsAndMessaging::GetForegroundWindow,
        },
    };
    let Ok(hwnd) = window.hwnd() else { return };
    let target = HWND(hwnd.0);
    unsafe {
        let foreground = GetForegroundWindow();
        if foreground.is_invalid() || foreground == target {
            return;
        }
        let Ok(manager): windows::core::Result<IVirtualDesktopManager> =
            CoCreateInstance(&VirtualDesktopManager, None, CLSCTX_ALL)
        else {
            return;
        };
        if manager
            .IsWindowOnCurrentVirtualDesktop(target)
            .is_ok_and(|flag| !flag.as_bool())
        {
            if let Ok(desktop) = manager.GetWindowDesktopId(foreground) {
                let _ = manager.MoveWindowToDesktop(target, &desktop);
            }
        }
    }
}

#[cfg(not(windows))]
fn move_to_current_desktop(_window: &WebviewWindow) {}

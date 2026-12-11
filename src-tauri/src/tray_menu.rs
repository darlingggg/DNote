use std::sync::Mutex;

use tauri::{
    tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent},
    AppHandle, Emitter, EventTarget, Manager, PhysicalPosition, WebviewUrl, WebviewWindow,
    WebviewWindowBuilder, WindowEvent,
};

use crate::store::{err, Result, Store};

pub const LABEL: &str = "tray-menu";
const WIDTH: f64 = 252.0;
const HEIGHT: f64 = 336.0;

#[derive(Default)]
struct MenuState {
    ready: bool,
    open: bool,
    pending: Option<PhysicalPosition<f64>>,
    skip_left_release: bool,
}

pub fn install(app: &AppHandle) -> tauri::Result<()> {
    app.manage(Mutex::new(MenuState::default()));
    let menu = WebviewWindowBuilder::new(app, LABEL, WebviewUrl::App("index.html".into()))
        .title("DNote 便签菜单")
        .inner_size(WIDTH, HEIGHT)
        .decorations(false)
        .transparent(true)
        .shadow(false)
        .resizable(false)
        .minimizable(false)
        .maximizable(false)
        .skip_taskbar(true)
        .always_on_top(true)
        .focused(false)
        .visible(false)
        .build()?;
    let window = menu.clone();
    menu.on_window_event(move |event| match event {
        WindowEvent::Focused(false) => {
            let _ = dismiss(&window);
        }
        WindowEvent::CloseRequested { api, .. } => {
            api.prevent_close();
            let _ = dismiss(&window);
        }
        _ => {}
    });

    TrayIconBuilder::new()
        .icon(
            app.default_window_icon()
                .expect("embedded app icon")
                .clone(),
        )
        .tooltip("DNote 便签")
        .on_tray_icon_event(|tray, event| {
            let app = tray.app_handle();
            match event {
                TrayIconEvent::Click {
                    position,
                    button,
                    button_state: MouseButtonState::Up,
                    ..
                } if matches!(button, MouseButton::Left | MouseButton::Right) => {
                    let state = app.state::<Mutex<MenuState>>();
                    let mut menu = state.lock().unwrap();
                    if button == MouseButton::Left && std::mem::take(&mut menu.skip_left_release) {
                        return;
                    }
                    if !menu.ready {
                        menu.pending = Some(position);
                        return;
                    }
                    drop(menu);
                    if let Err(error) = open(app, position) {
                        let _ = app.emit("app-error", error);
                    }
                }
                TrayIconEvent::DoubleClick {
                    button: MouseButton::Left,
                    ..
                } => {
                    let state = app.state::<Mutex<MenuState>>();
                    let mut menu = state.lock().unwrap();
                    menu.skip_left_release = true;
                    menu.pending = None;
                    drop(menu);
                    if let Some(window) = app.get_webview_window(LABEL) {
                        let _ = dismiss(&window);
                    }
                    crate::dispatch(app, "show");
                }
                _ => {}
            }
        })
        .build(app)?;
    Ok(())
}

fn open(app: &AppHandle, point: PhysicalPosition<f64>) -> Result<()> {
    let window = app.get_webview_window(LABEL).ok_or("找不到托盘菜单")?;
    if window.is_focused().unwrap_or(false) {
        return dismiss(&window);
    }
    if let Some(monitor) = app
        .monitor_from_point(point.x, point.y)
        .map_err(err)?
        .or(app.primary_monitor().map_err(err)?)
    {
        let area = monitor.work_area();
        let scale = monitor.scale_factor();
        let width = (WIDTH * scale).round() as i32;
        let height = (HEIGHT * scale).round() as i32;
        let inset = (10.0 * scale).round() as i32;
        let left = area.position.x;
        let top = area.position.y;
        let right = left + area.size.width as i32;
        let bottom = top + area.size.height as i32;
        let x = (point.x.round() as i32 - width + inset * 3).clamp(left, (right - width).max(left));
        let above = point.y.round() as i32 - height - inset;
        let y = (if above >= top {
            above
        } else {
            point.y.round() as i32 + inset
        })
        .clamp(top, (bottom - height).max(top));
        window
            .set_position(PhysicalPosition::new(x, y))
            .map_err(err)?;
    }
    let shortcuts = app
        .state::<Store>()
        .read(|data| data.preferences.shortcuts.clone());
    app.state::<Mutex<MenuState>>().lock().unwrap().open = true;
    window
        .emit_to(
            EventTarget::webview_window(LABEL),
            "tray-menu-opened",
            shortcuts,
        )
        .map_err(err)?;
    window.show().map_err(err)?;
    window.set_focus().map_err(err)
}

fn dismiss(window: &WebviewWindow) -> Result<()> {
    let state = window.state::<Mutex<MenuState>>();
    if !std::mem::take(&mut state.lock().unwrap().open) {
        return Ok(());
    }
    window
        .emit_to(EventTarget::webview_window(LABEL), "tray-menu-closing", ())
        .map_err(err)
}

#[tauri::command]
pub fn tray_menu_hidden(window: WebviewWindow) -> Result<()> {
    if window.label() == LABEL && !window.state::<Mutex<MenuState>>().lock().unwrap().open {
        window.hide().map_err(err)?;
    }
    Ok(())
}

#[tauri::command]
pub fn tray_menu_ready(window: WebviewWindow) -> Result<()> {
    if window.label() != LABEL {
        return Ok(());
    }
    let pending = {
        let state = window.state::<Mutex<MenuState>>();
        let mut menu = state.lock().unwrap();
        menu.ready = true;
        menu.pending.take()
    };
    if let Some(point) = pending {
        open(window.app_handle(), point)?;
    }
    Ok(())
}

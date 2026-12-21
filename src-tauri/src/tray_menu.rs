use std::{sync::Mutex, time::Duration};

use tauri::{
    image::Image,
    tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent},
    AppHandle, Emitter, EventTarget, Manager, PhysicalPosition, WebviewUrl, WebviewWindow,
    WebviewWindowBuilder, WindowEvent,
};
use tauri_plugin_updater::UpdaterExt;

use crate::store::{err, Result, Store};

pub const LABEL: &str = "tray-menu";
const TRAY_ID: &str = "dnote";
const WIDTH: f64 = 330.0;
const HEIGHT: f64 = 456.0;

#[derive(Default)]
struct MenuState {
    anchor: Option<(PhysicalPosition<f64>, tauri::Rect)>,
    ready: bool,
    open: bool,
    pending: Option<(PhysicalPosition<f64>, tauri::Rect)>,
    skip_left_release: bool,
    update: UpdateNotice,
}

#[derive(Default, PartialEq)]
enum UpdateNotice {
    #[default]
    Pending,
    Available,
    Seen,
}

impl UpdateNotice {
    fn transition(&mut self, next: Self) -> Option<bool> {
        if *self == Self::Seen {
            return None;
        }
        let was_available = *self == Self::Available;
        let available = next == Self::Available;
        *self = next;
        (was_available != available).then_some(available)
    }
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

    TrayIconBuilder::with_id(TRAY_ID)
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
                    rect,
                    button,
                    button_state: MouseButtonState::Up,
                    ..
                } if matches!(button, MouseButton::Left | MouseButton::Right) => {
                    let state = app.state::<Mutex<MenuState>>();
                    let mut menu = state.lock().unwrap();
                    if button == MouseButton::Left {
                        let skip = std::mem::take(&mut menu.skip_left_release);
                        menu.pending = None;
                        drop(menu);
                        if !skip {
                            crate::dispatch(app, "recent");
                        }
                        return;
                    }
                    if !menu.ready {
                        menu.pending = Some((position, rect));
                        return;
                    }
                    drop(menu);
                    if let Err(error) = open(app, position, rect) {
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
                }
                _ => {}
            }
        })
        .build(app)?;
    Ok(())
}

pub fn check_for_update(app: &AppHandle) {
    let app = app.clone();
    tauri::async_runtime::spawn(async move {
        let result = async {
            app.updater_builder()
                .timeout(Duration::from_secs(15))
                .build()?
                .check()
                .await
        }
        .await;
        match result {
            Ok(Some(_)) => set_update_notice(&app, UpdateNotice::Available),
            Ok(None) => {}
            Err(error) => eprintln!("启动时检查更新失败：{error}"),
        }
    });
}

pub fn acknowledge_update(app: &AppHandle) {
    set_update_notice(app, UpdateNotice::Seen);
}

fn set_update_notice(app: &AppHandle, notice: UpdateNotice) {
    let handle = app.clone();
    let _ = app.run_on_main_thread(move || {
        let state = handle.state::<Mutex<MenuState>>();
        let Some(available) = state.lock().unwrap().update.transition(notice) else {
            return;
        };
        let (Some(tray), Some(icon)) = (handle.tray_by_id(TRAY_ID), handle.default_window_icon())
        else {
            return;
        };
        let (image, tooltip) = if available {
            (with_update_dot(icon), "DNote 便签 · 有可用更新")
        } else {
            (icon.clone(), "DNote 便签")
        };
        if let Err(error) = tray
            .set_icon(Some(image))
            .and_then(|()| tray.set_tooltip(Some(tooltip)))
        {
            eprintln!("无法设置托盘更新提示：{error}");
        }
    });
}

fn with_update_dot(icon: &Image<'_>) -> Image<'static> {
    let (width, height) = (icon.width(), icon.height());
    let size = width.min(height) as f32;
    let (center_x, center_y) = (width as f32 - size * 0.20, size * 0.20);
    let mut rgba = icon.rgba().to_vec();
    for (radius, color) in [
        (size * 0.17, [255, 255, 255]),
        (size * 0.125, [255, 59, 48]),
    ] {
        for (index, pixel) in rgba.chunks_exact_mut(4).enumerate() {
            let x = (index % width as usize) as f32 + 0.5;
            let y = (index / width as usize) as f32 + 0.5;
            let coverage = (radius + 0.5 - (x - center_x).hypot(y - center_y)).clamp(0.0, 1.0);
            if coverage > 0.0 {
                let remaining = (1.0 - coverage) * f32::from(pixel[3]) / 255.0;
                let alpha = coverage + remaining;
                for (channel, tint) in pixel.iter_mut().zip(color) {
                    *channel = ((tint as f32 * coverage + f32::from(*channel) * remaining) / alpha)
                        .round() as u8;
                }
                pixel[3] = (alpha * 255.0).round() as u8;
            }
        }
    }
    Image::new_owned(rgba, width, height)
}

fn open(app: &AppHandle, point: PhysicalPosition<f64>, rect: tauri::Rect) -> Result<()> {
    let window = app.get_webview_window(LABEL).ok_or("找不到托盘菜单")?;
    if window.is_focused().unwrap_or(false) {
        return dismiss(&window);
    }
    let has_update =
        app.state::<Mutex<MenuState>>().lock().unwrap().update == UpdateNotice::Available;
    let snapshot = app
        .state::<Store>()
        .read(|data| {
            let mut active: Vec<_> = data.notes.iter().rev().filter(|n| n.archived_at.is_none()).collect();
            active.sort_by_key(|n| std::cmp::Reverse(n.last_used));
            serde_json::json!({
                "shortcuts": data.preferences.shortcuts,
                "hasUpdate": has_update,
                "active": active.len(), "archived": data.notes.len() - active.len(),
                "reminders": active.iter().filter(|n| n.reminder_at.is_some() && !n.reminder_fired).count(),
                "recent": active.iter().take(3).map(|n| serde_json::json!({"id": n.id, "preview": n.summary(), "color": n.color, "customColor": n.custom_color})).collect::<Vec<_>>()
            })
        });
    {
        let state = app.state::<Mutex<MenuState>>();
        let mut menu = state.lock().unwrap();
        menu.open = true;
        menu.anchor = Some((point, rect));
    }
    window
        .emit_to(
            EventTarget::webview_window(LABEL),
            "tray-menu-opened",
            snapshot,
        )
        .map_err(err)
}

#[tauri::command]
pub fn present_tray_menu(
    window: WebviewWindow,
    logical_height: f64,
    expanded_height: f64,
) -> Result<()> {
    if window.label() != LABEL || !logical_height.is_finite() || !expanded_height.is_finite() {
        return Ok(());
    }
    let state = window.state::<Mutex<MenuState>>();
    let anchor = {
        let menu = state.lock().unwrap();
        if !menu.open {
            return Ok(());
        }
        menu.anchor
    };
    let Some((point, rect)) = anchor else {
        return Ok(());
    };
    let app = window.app_handle();
    if let Some(monitor) = app
        .monitor_from_point(point.x, point.y)
        .map_err(err)?
        .or(app.primary_monitor().map_err(err)?)
    {
        let area = monitor.work_area();
        let scale = monitor.scale_factor();
        let width = (WIDTH * scale).round() as i32;
        let height = ((logical_height * scale).ceil() as i32).min(area.size.height as i32);
        // Anchor the disclosure button at the same screen position in both states.
        let anchor_height = ((expanded_height * scale).ceil() as i32).min(area.size.height as i32);
        window
            .set_size(tauri::PhysicalSize::new(width as u32, height as u32))
            .map_err(err)?;
        let origin = rect.position.to_physical::<i32>(scale);
        let icon = rect.size.to_physical::<u32>(scale);
        let left = area.position.x;
        let top = area.position.y;
        let right = left + area.size.width as i32;
        let bottom = top + area.size.height as i32;
        let (px, py) = (point.x.round() as i32, point.y.round() as i32);
        // The overflow flyout can close before Explorer reports the icon rectangle.
        let (ix, iy, iw, ih) = if px >= origin.x - 4
            && px <= origin.x + icon.width as i32 + 4
            && py >= origin.y - 4
            && py <= origin.y + icon.height as i32 + 4
        {
            (origin.x, origin.y, icon.width as i32, icon.height as i32)
        } else {
            (px, py, 0, 0)
        };
        let (x, y) = if ix >= right {
            (right - width, iy + ih - anchor_height)
        } else if ix + iw <= left {
            (left, iy + ih - anchor_height)
        } else if iy - anchor_height >= top {
            (ix + iw - width, iy - anchor_height)
        } else {
            (ix + iw - width, iy + ih)
        };
        let x = x.clamp(left, (right - width).max(left));
        let y = y.clamp(top, (bottom - anchor_height).max(top));
        window
            .set_position(PhysicalPosition::new(x, y))
            .map_err(err)?;
    }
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
    if let Some((point, rect)) = pending {
        open(window.app_handle(), point, rect)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::UpdateNotice;

    #[test]
    fn opening_updates_keeps_badge_cleared_for_the_rest_of_the_launch() {
        let mut notice = UpdateNotice::default();
        assert_eq!(notice.transition(UpdateNotice::Available), Some(true));
        assert_eq!(notice.transition(UpdateNotice::Seen), Some(false));
        assert_eq!(notice.transition(UpdateNotice::Available), None);

        let mut next_launch = UpdateNotice::default();
        assert_eq!(next_launch.transition(UpdateNotice::Available), Some(true));

        let mut still_checking = UpdateNotice::default();
        assert_eq!(still_checking.transition(UpdateNotice::Seen), None);
        assert_eq!(still_checking.transition(UpdateNotice::Available), None);
    }
}

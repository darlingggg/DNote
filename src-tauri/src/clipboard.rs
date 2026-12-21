use std::sync::Mutex;

use serde::Serialize;
use serde_json::Value;
use tauri::{AppHandle, Emitter, Manager, WebviewWindow};
use tauri_plugin_notification::NotificationExt;

use crate::store::{document_text, err, Note, Result};
use crate::{create_note, tray_menu};

static CLIPBOARD: Mutex<()> = Mutex::new(());
const MAX_TEXT_BYTES: usize = 2 * 1024 * 1024;

#[derive(Clone, Serialize)]
struct TextCapture {
    text: String,
    html: String,
}

pub fn capture(app: &AppHandle) -> Result<()> {
    if let Err(message) = capture_note(app) {
        notify(app, &message);
        return Err(message);
    }
    Ok(())
}

fn capture_note(app: &AppHandle) -> Result<()> {
    let _lock = CLIPBOARD.lock().unwrap();
    let mut clipboard = arboard::Clipboard::new().map_err(err)?;
    let text = clipboard.get_text().unwrap_or_default();
    let html = clipboard.get().html().unwrap_or_default();
    if text.len().max(html.len()) > MAX_TEXT_BYTES {
        return Err("剪贴板内容太长，请分段复制".into());
    }
    if !text.trim().is_empty() || !html.trim().is_empty() {
        let tray = app
            .get_webview_window(tray_menu::LABEL)
            .ok_or("便签正在启动，请稍后再试")?;
        return tray
            .emit_to(
                tauri::EventTarget::webview_window(tray_menu::LABEL),
                "clipboard-note",
                TextCapture { text, html },
            )
            .map_err(err);
    }
    let image = clipboard.get_image().map_err(|error| match error {
        arboard::Error::ContentNotAvailable => "剪贴板没有可用的文字或图片".to_owned(),
        _ => err(error),
    })?;
    drop(clipboard);
    drop(_lock);
    if image.width.saturating_mul(image.height) > 24_000_000 {
        return Err("剪贴板图片尺寸太大".into());
    }
    let mut bytes = Vec::new();
    let mut encoder = png::Encoder::new(&mut bytes, image.width as u32, image.height as u32);
    encoder.set_color(png::ColorType::Rgba);
    encoder.set_depth(png::BitDepth::Eight);
    let mut writer = encoder.write_header().map_err(err)?;
    writer.write_image_data(&image.bytes).map_err(err)?;
    writer.finish().map_err(err)?;
    create_note(
        app,
        Note {
            title: "剪贴板图片".into(),
            preview: "图片".into(),
            ..Default::default()
        },
        Some(&bytes),
    )
}

#[tauri::command]
pub async fn create_clipboard_note(window: WebviewWindow, doc: Value, title: String) -> Result<()> {
    if window.label() != tray_menu::LABEL || doc["type"] != "doc" {
        return Err("剪贴板便签内容无效".into());
    }
    let preview = document_text(&doc).chars().take(500).collect();
    create_note(
        window.app_handle(),
        Note {
            title: title.trim().chars().take(120).collect(),
            doc,
            preview,
            ..Default::default()
        },
        None,
    )
}

fn notify(app: &AppHandle, message: &str) {
    let _ = app
        .notification()
        .builder()
        .title("无法从剪贴板新建便签")
        .body(message)
        .show();
}

#[tauri::command]
pub fn notify_clipboard_error(window: WebviewWindow, message: String) {
    if window.label() == tray_menu::LABEL {
        notify(window.app_handle(), &message);
    }
}

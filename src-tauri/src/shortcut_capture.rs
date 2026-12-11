use crate::store::{err, Result};
use std::{
    cell::Cell,
    sync::atomic::{AtomicIsize, Ordering},
};
use tauri::WebviewWindow;
use windows::Win32::UI::{
    Input::{
        GetRegisteredRawInputDevices, RegisterRawInputDevices, RAWINPUTDEVICE, RIDEV_NOHOTKEYS,
        RIDEV_REMOVE,
    },
    WindowsAndMessaging::GetForegroundWindow,
};

static SETTINGS_HWND: AtomicIsize = AtomicIsize::new(0);
thread_local! {
    // The app's main thread owns registration, including restoration of Tao's device target.
    static RESTORE: Cell<Option<RAWINPUTDEVICE>> = const { Cell::new(None) };
}

fn register(device: RAWINPUTDEVICE) -> Result<()> {
    unsafe { RegisterRawInputDevices(&[device], size_of::<RAWINPUTDEVICE>() as u32) }.map_err(err)
}

pub fn focus_changed(focused: bool) -> Result<()> {
    RESTORE.with(|restore| {
        if !focused || SETTINGS_HWND.load(Ordering::Acquire) == 0 {
            if let Some(previous) = restore.get() {
                register(previous)?;
                restore.set(None);
            }
        } else if restore.get().is_none() {
            let mut count = 0;
            let size = size_of::<RAWINPUTDEVICE>() as u32;
            if unsafe { GetRegisteredRawInputDevices(None, &mut count, size) } == u32::MAX {
                return Err(err(windows::core::Error::from_win32()));
            }
            let mut devices = vec![RAWINPUTDEVICE::default(); count as usize];
            if count > 0
                && unsafe {
                    GetRegisteredRawInputDevices(Some(devices.as_mut_ptr()), &mut count, size)
                } == u32::MAX
            {
                return Err(err(windows::core::Error::from_win32()));
            }
            let keyboard = RAWINPUTDEVICE {
                usUsagePage: 1,
                usUsage: 6,
                dwFlags: RIDEV_NOHOTKEYS,
                ..Default::default()
            };
            let previous = devices
                .into_iter()
                .find(|d| d.usUsagePage == 1 && d.usUsage == 6)
                .unwrap_or(RAWINPUTDEVICE {
                    dwFlags: RIDEV_REMOVE,
                    ..keyboard
                });
            register(keyboard)?;
            restore.set(Some(previous));
        }
        Ok(())
    })
}

pub fn stop() -> Result<()> {
    SETTINGS_HWND.store(0, Ordering::Release);
    focus_changed(false)
}

pub fn active() -> bool {
    let hwnd = SETTINGS_HWND.load(Ordering::Acquire);
    hwnd != 0 && unsafe { GetForegroundWindow().0 as isize == hwnd }
}

#[tauri::command]
pub async fn set_shortcut_capture(window: WebviewWindow, enabled: bool) -> Result<()> {
    if window.label() != "settings" {
        return Err("仅偏好设置可录制快捷键".into());
    }
    let hwnd = window.hwnd().map_err(err)?.0 as isize;
    let (send, mut receive) = tauri::async_runtime::channel(1);
    window
        .run_on_main_thread(move || {
            let result = if enabled {
                SETTINGS_HWND.store(hwnd, Ordering::Release);
                focus_changed(active())
            } else {
                stop()
            };
            let _ = send.try_send(result);
        })
        .map_err(err)?;
    receive.recv().await.ok_or("偏好设置已关闭")?
}

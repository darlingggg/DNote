use crate::store::Result;
use serde::Serialize;

#[derive(Serialize)]
pub struct Font {
    name: String,
    family: String,
}

#[tauri::command]
pub async fn local_fonts() -> Result<Vec<Font>> {
    #[cfg(windows)]
    {
        use crate::store::err;
        use windows::{
            core::{w, PCWSTR},
            Win32::{
                Globalization::GetUserDefaultLocaleName,
                Graphics::DirectWrite::{
                    DWriteCreateFactory, IDWriteFactory, IDWriteLocalizedStrings,
                    DWRITE_FACTORY_TYPE_SHARED,
                },
            },
        };

        fn lookup(names: &IDWriteLocalizedStrings, locale: PCWSTR) -> Option<u32> {
            let mut index = 0;
            let mut exists = false.into();
            unsafe {
                names.FindLocaleName(locale, &mut index, &mut exists).ok()?;
            }
            exists.as_bool().then_some(index)
        }

        fn read_name(names: &IDWriteLocalizedStrings, index: u32) -> windows::core::Result<String> {
            unsafe {
                let length = names.GetStringLength(index)? as usize;
                let mut name = vec![0; length + 1];
                names.GetString(index, &mut name)?;
                Ok(String::from_utf16_lossy(&name[..length]))
            }
        }

        let mut locale = [0u16; 85];
        let mut installed = Vec::new();
        unsafe {
            GetUserDefaultLocaleName(&mut locale);
            let factory: IDWriteFactory =
                DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED).map_err(err)?;
            let mut collection = None;
            factory
                .GetSystemFontCollection(&mut collection, true)
                .map_err(err)?;
            let collection = collection.ok_or("无法读取 Windows 字体列表")?;
            for index in 0..collection.GetFontFamilyCount() {
                let names = collection
                    .GetFontFamily(index)
                    .and_then(|family| family.GetFamilyNames());
                let Ok(names) = names else { continue };
                let english = lookup(&names, w!("en-US"));
                let local = lookup(&names, PCWSTR(locale.as_ptr()))
                    .or(english)
                    .unwrap_or(0);
                let Ok(name) = read_name(&names, local) else {
                    continue;
                };
                let family = english
                    .and_then(|index| read_name(&names, index).ok())
                    .unwrap_or_else(|| name.clone());
                installed.push(Font { name, family });
            }
        }
        installed.sort_by_cached_key(|font| font.name.to_lowercase());
        installed.dedup_by(|left, right| left.family == right.family);
        Ok(installed)
    }
    #[cfg(not(windows))]
    {
        Ok(Vec::new())
    }
}

use std::{
    fs,
    io::Write,
    path::{Path, PathBuf},
    sync::Mutex,
    time::{SystemTime, UNIX_EPOCH},
};

use serde::{Deserialize, Serialize};
use serde_json::Value;
use uuid::Uuid;

pub type Result<T> = std::result::Result<T, String>;

pub fn err(error: impl std::fmt::Display) -> String {
    error.to_string()
}

pub fn now() -> u64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_millis() as u64
}

#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Color {
    #[default]
    Yellow,
    Mint,
    Blue,
    Pink,
}

#[derive(Clone, Copy, Deserialize, PartialEq, Serialize)]
pub struct Bounds {
    pub x: i32,
    pub y: i32,
    pub width: f64,
    pub height: f64,
}

#[derive(Clone, Copy, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Edge {
    Left,
    Right,
    Top,
}

#[derive(Clone, Deserialize, Serialize)]
#[serde(default, rename_all = "camelCase")]
pub struct Note {
    pub id: String,
    pub color: Color,
    pub custom_color: Option<String>,
    pub doc: Value,
    pub preview: String,
    pub pinned: bool,
    pub opacity: u8,
    pub font_family: Option<String>,
    pub hidden: bool,
    pub archived_at: Option<u64>,
    pub reminder_at: Option<u64>,
    pub reminder_fired: bool,
    pub bounds: Option<Bounds>,
    pub edge: Option<Edge>,
}

impl Default for Note {
    fn default() -> Self {
        Self {
            id: Uuid::new_v4().to_string(),
            color: Color::Yellow,
            custom_color: None,
            doc: serde_json::json!({"type":"doc","content":[{"type":"paragraph"}]}),
            preview: String::new(),
            pinned: true,
            opacity: 100,
            font_family: None,
            hidden: false,
            archived_at: None,
            reminder_at: None,
            reminder_fired: false,
            bounds: None,
            edge: None,
        }
    }
}

pub fn default_shortcuts() -> [String; 3] {
    ["Alt+1".into(), "Alt+2".into(), "Alt+3".into()]
}

#[derive(Clone, Deserialize, Serialize)]
#[serde(default, rename_all = "camelCase")]
pub struct Preferences {
    pub shortcuts: [String; 3],
    pub dock_at_edges: bool,
    pub follow_desktop: bool,
}

impl Default for Preferences {
    fn default() -> Self {
        Self {
            shortcuts: default_shortcuts(),
            dock_at_edges: true,
            follow_desktop: true,
        }
    }
}

#[derive(Clone, Default, Deserialize, Serialize)]
#[serde(default)]
pub struct Data {
    pub notes: Vec<Note>,
    pub preferences: Preferences,
}

impl Data {
    pub fn note(&self, id: &str) -> Result<&Note> {
        self.notes
            .iter()
            .find(|note| note.id == id)
            .ok_or_else(|| "找不到这张便签".into())
    }

    pub fn note_mut(&mut self, id: &str) -> Result<&mut Note> {
        self.notes
            .iter_mut()
            .find(|note| note.id == id)
            .ok_or_else(|| "找不到这张便签".into())
    }
}

pub struct Store {
    pub root: PathBuf,
    pub data: Mutex<Data>,
}

impl Store {
    pub fn open(root: PathBuf) -> Result<Self> {
        fs::create_dir_all(&root).map_err(err)?;
        let data = match fs::read(root.join("notes.json")) {
            Ok(bytes) => serde_json::from_slice(&bytes).map_err(err)?,
            Err(error) if error.kind() == std::io::ErrorKind::NotFound => Data::default(),
            Err(error) => return Err(err(error)),
        };
        Ok(Self {
            root,
            data: Mutex::new(data),
        })
    }

    pub fn read<T>(&self, read: impl FnOnce(&Data) -> T) -> T {
        read(&self.data.lock().unwrap())
    }

    pub fn update<T>(&self, edit: impl FnOnce(&mut Data) -> Result<T>) -> Result<T> {
        let mut data = self.data.lock().unwrap();
        let mut changed = data.clone();
        let result = edit(&mut changed)?;
        atomic_write(
            &self.root.join("notes.json"),
            &serde_json::to_vec(&changed).map_err(err)?,
        )?;
        *data = changed;
        Ok(result)
    }
}

pub fn atomic_write(path: &Path, bytes: &[u8]) -> Result<()> {
    let parent = path.parent().ok_or("数据目录无效")?;
    let mut temporary = tempfile::NamedTempFile::new_in(parent).map_err(err)?;
    temporary.write_all(bytes).map_err(err)?;
    temporary.as_file().sync_all().map_err(err)?;
    temporary.persist(path).map_err(err)?;
    Ok(())
}

pub const MAX_IMAGE_BYTES: usize = 10 * 1024 * 1024;

pub fn image_extension(bytes: &[u8]) -> Option<&'static str> {
    if bytes.starts_with(b"\x89PNG\r\n\x1a\n") {
        Some("png")
    } else if bytes.starts_with(&[0xff, 0xd8, 0xff]) {
        Some("jpg")
    } else if bytes.starts_with(b"GIF87a") || bytes.starts_with(b"GIF89a") {
        Some("gif")
    } else if bytes.starts_with(b"RIFF") && bytes.get(8..12) == Some(b"WEBP") {
        Some("webp")
    } else {
        None
    }
}

pub fn attachment_path(root: &Path, path: &str) -> Option<(PathBuf, &'static str)> {
    let (note, filename) = path.strip_prefix('/')?.split_once('/')?;
    let (image, ext) = filename.split_once('.')?;
    let note = Uuid::parse_str(note).ok()?;
    let image = Uuid::parse_str(image).ok()?;
    let content_type = match ext {
        "png" => "image/png",
        "jpg" => "image/jpeg",
        "gif" => "image/gif",
        "webp" => "image/webp",
        _ => return None,
    };
    Some((
        root.join("attachments")
            .join(note.to_string())
            .join(format!("{image}.{ext}")),
        content_type,
    ))
}

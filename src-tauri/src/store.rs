use std::{
    fs,
    io::Write,
    path::{Path, PathBuf},
    sync::{Mutex, RwLock},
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
    pub last_used: u64,
    pub id: String,
    pub color: Color,
    pub custom_color: Option<String>,
    pub doc: Value,
    pub title: String,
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
            last_used: 0,
            id: Uuid::new_v4().to_string(),
            color: Color::Yellow,
            custom_color: None,
            doc: serde_json::json!({"type":"doc","content":[{"type":"paragraph"}]}),
            title: String::new(),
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

impl Note {
    pub fn summary(&self) -> &str {
        if self.title.is_empty() {
            &self.preview
        } else {
            &self.title
        }
    }
}

pub type ShortcutKeys = [String; 5];

pub fn default_shortcuts() -> ShortcutKeys {
    ["Alt+1", "Alt+2", "Alt+3", "Alt+4", "Alt+5"].map(str::to_owned)
}

fn deserialize_shortcuts<'de, D: serde::Deserializer<'de>>(
    deserializer: D,
) -> std::result::Result<ShortcutKeys, D::Error> {
    let values = Vec::<String>::deserialize(deserializer)?;
    let mut shortcuts = default_shortcuts();
    let previous_len = values.len();
    for (target, value) in shortcuts.iter_mut().zip(values) {
        *target = value;
    }
    for index in previous_len..shortcuts.len() {
        use tauri_plugin_global_shortcut::Shortcut;
        let default_key = shortcuts[index].parse::<Shortcut>().ok();
        if shortcuts[..index].iter().any(|key| {
            key.parse::<Shortcut>()
                .is_ok_and(|key| Some(key) == default_key)
        }) {
            shortcuts[index].clear();
        }
    }
    Ok(shortcuts)
}

#[derive(Clone, Deserialize, Serialize)]
#[serde(default, rename_all = "camelCase")]
pub struct Preferences {
    pub font_family: Option<String>,
    #[serde(deserialize_with = "deserialize_shortcuts")]
    pub shortcuts: ShortcutKeys,
    pub dock_at_edges: bool,
    pub follow_desktop: bool,
    pub completion_stamp: CompletionStamp,
}

#[derive(Clone, Copy, Default, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "camelCase")]
pub enum CompletionStamp {
    #[default]
    Done,
    Submitted,
    Finished,
}

pub fn document_text(doc: &Value) -> String {
    fn append(node: &Value, text: &mut String) {
        if let Some(value) = node.get("text").and_then(Value::as_str) {
            text.push_str(value);
        } else if matches!(node["type"].as_str(), Some("image")) {
            text.push_str(node["attrs"]["alt"].as_str().unwrap_or(""));
            text.push(' ');
        } else if let Some(children) = node.get("content").and_then(Value::as_array) {
            for child in children {
                append(child, text);
            }
            if !text.ends_with(char::is_whitespace) {
                text.push(' ');
            }
        } else if node["type"] == "hardBreak" {
            text.push(' ');
        }
    }
    let mut text = String::new();
    append(doc, &mut text);
    text.split_whitespace().collect::<Vec<_>>().join(" ")
}

#[derive(Clone, Debug, Default, PartialEq, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TaskProgress {
    pub done: usize,
    pub total: usize,
    pub next_task: Option<String>,
}

pub fn task_progress(doc: &Value) -> TaskProgress {
    fn count(node: &Value, progress: &mut TaskProgress) {
        let children = node.get("content").and_then(Value::as_array);
        if node["type"] == "taskItem" {
            progress.total += 1;
            if node["attrs"]["checked"] == true {
                progress.done += 1;
            } else if progress.next_task.is_none() {
                let label = children
                    .and_then(|nodes| nodes.first())
                    .map(document_text)
                    .unwrap_or_default();
                progress.next_task = Some(if label.is_empty() {
                    "未填写的待办".into()
                } else {
                    label.chars().take(120).collect()
                });
            }
        }
        if let Some(children) = children {
            for child in children {
                count(child, progress);
            }
        }
    }
    let mut progress = TaskProgress::default();
    count(doc, &mut progress);
    progress
}

impl Default for Preferences {
    fn default() -> Self {
        Self {
            font_family: None,
            shortcuts: default_shortcuts(),
            dock_at_edges: true,
            follow_desktop: true,
            completion_stamp: CompletionStamp::default(),
        }
    }
}

#[derive(Clone, Default, Deserialize, Serialize)]
#[serde(default)]
pub struct Data {
    pub notes: Vec<Note>,
    pub preferences: Preferences,
    pub templates: Vec<NoteTemplate>,
}

#[derive(Clone, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct NoteTemplate {
    pub id: String,
    pub name: String,
    pub title: String,
    pub doc: Value,
    pub color: Color,
    pub custom_color: Option<String>,
    pub font_family: Option<String>,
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
    locator: PathBuf,
    pub root: RwLock<PathBuf>,
    pub data: Mutex<Data>,
}

impl Store {
    pub fn insert_note(&self, mut note: Note, image: Option<&[u8]>) -> Result<Note> {
        let id = note.id.clone();
        self.with_new_attachments(&id, |data, root| {
            if let Some(image) = image {
                let src = write_image(root, &note.id, image)?;
                note.doc = serde_json::json!({"type":"doc","content":[{
                    "type":"image","attrs":{"src":src,"alt":"剪贴板图片"}
                }]});
            } else {
                copy_document_images(root, &mut note.doc, &note.id)?;
            }
            data.notes.push(note.clone());
            Ok(note)
        })
    }

    pub fn with_new_attachments<T>(
        &self,
        id: &str,
        insert: impl FnOnce(&mut Data, &Path) -> Result<T>,
    ) -> Result<T> {
        let id = Uuid::parse_str(id).map_err(err)?;
        let mut directory = None;
        let saved = self.update(|data| {
            let root = self.root.read().unwrap();
            let target = root.join("attachments").join(id.to_string());
            if target.exists() {
                return Err("附件目录已存在".into());
            }
            directory = Some(target);
            insert(data, &root)
        });
        if saved.is_err() {
            if let Some(directory) = directory {
                let _ = fs::remove_dir_all(directory);
            }
        }
        saved
    }

    pub fn open(root: PathBuf) -> Result<Self> {
        fs::create_dir_all(&root).map_err(err)?;
        let locator = root.join("storage-location.json");
        let redirected = match fs::read(&locator) {
            Ok(bytes) => Some(serde_json::from_slice::<PathBuf>(&bytes).map_err(err)?),
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => None,
            Err(e) => return Err(err(e)),
        };
        let custom = redirected.is_some();
        let root = redirected.unwrap_or(root);
        let data = match fs::read(root.join("notes.json")) {
            Ok(bytes) => serde_json::from_slice(&bytes).map_err(err)?,
            Err(error) if !custom && error.kind() == std::io::ErrorKind::NotFound => {
                Data::default()
            }
            Err(error) => return Err(format!("无法读取便签目录 {}：{error}", root.display())),
        };
        Ok(Self {
            locator,
            root: RwLock::new(root),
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
            &self.root.read().unwrap().join("notes.json"),
            &serde_json::to_vec(&changed).map_err(err)?,
        )?;
        *data = changed;
        Ok(result)
    }

    pub fn relocate(&self, folder: &Path) -> Result<PathBuf> {
        let data = self.data.lock().unwrap();
        let mut root = self.root.write().unwrap();
        let target = folder.join("DNote 便签");
        if target == *root {
            return Ok(target);
        }
        let source = root.canonicalize().map_err(err)?;
        if folder.canonicalize().map_err(err)?.starts_with(&source) {
            return Err("请选择当前数据目录以外的文件夹".into());
        }
        if target.try_exists().map_err(err)? {
            return Err("所选位置已有「DNote 便签」文件夹，请选择其他位置以保留原有文件。".into());
        }
        let staging = tempfile::Builder::new()
            .prefix(".dsticky-")
            .tempdir_in(folder)
            .map_err(err)?;
        atomic_write(
            &staging.path().join("notes.json"),
            &serde_json::to_vec(&*data).map_err(err)?,
        )?;
        let attachments = root.join("attachments");
        if attachments.try_exists().map_err(err)? {
            copy_attachments(&attachments, &staging.path().join("attachments"))?;
        }
        fs::rename(staging.path(), &target).map_err(err)?;
        if let Err(e) = atomic_write(&self.locator, &serde_json::to_vec(&target).map_err(err)?) {
            let _ = fs::rename(&target, staging.path());
            return Err(e);
        }
        let previous = std::mem::replace(&mut *root, target.clone());
        for result in [
            fs::remove_file(previous.join("notes.json")),
            fs::remove_dir_all(attachments),
        ] {
            if let Err(e) = result {
                if e.kind() != std::io::ErrorKind::NotFound {
                    return Err(format!(
                        "已切换到 {}，旧目录有文件未能清理：{e}",
                        target.display()
                    ));
                }
            }
        }
        Ok(target)
    }
}

fn copy_attachments(source: &Path, destination: &Path) -> Result<()> {
    use std::os::windows::fs::MetadataExt;
    let metadata = fs::symlink_metadata(source).map_err(err)?;
    if metadata.file_attributes() & 0x400 != 0 {
        return Err(format!("附件目录包含重解析点：{}", source.display()));
    }
    if metadata.is_dir() {
        fs::create_dir(destination).map_err(err)?;
        for entry in fs::read_dir(source).map_err(err)? {
            let entry = entry.map_err(err)?;
            copy_attachments(&entry.path(), &destination.join(entry.file_name()))?;
        }
    } else {
        fs::copy(source, destination).map_err(err)?;
        fs::OpenOptions::new()
            .write(true)
            .open(destination)
            .and_then(|file| file.sync_all())
            .map_err(err)?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn existing_shortcut_bindings_survive_the_new_actions() {
        let preferences: Preferences = serde_json::from_value(serde_json::json!({
            "shortcuts": ["Ctrl+Alt+N", "", "Alt+9"]
        }))
        .unwrap();
        assert_eq!(
            preferences.shortcuts,
            ["Ctrl+Alt+N", "", "Alt+9", "Alt+4", "Alt+5"]
        );
        let preferences: Preferences = serde_json::from_value(serde_json::json!({
            "shortcuts": ["alt+4", "Alt+5", "Alt+3"]
        }))
        .unwrap();
        assert_eq!(preferences.shortcuts, ["alt+4", "Alt+5", "Alt+3", "", ""]);
    }

    #[test]
    fn nested_task_progress_keeps_the_first_unfinished_label() {
        let doc = serde_json::json!({"type":"doc","content":[{"type":"taskList","content":[
            {"type":"taskItem","attrs":{"checked":true},"content":[{"type":"paragraph"},
                {"type":"taskList","content":[{"type":"taskItem","attrs":{"checked":false},"content":[
                    {"type":"paragraph","content":[{"type":"text","text":"子待办"}]}
                ]}]}
            ]},
            {"type":"taskItem","attrs":{"checked":false},"content":[{"type":"paragraph"}]}
        ]}]});
        assert_eq!(
            task_progress(&doc),
            TaskProgress {
                done: 1,
                total: 3,
                next_task: Some("子待办".into())
            }
        );
    }

    #[test]
    fn note_summary_prefers_title_and_accepts_legacy_notes() {
        let mut note: Note =
            serde_json::from_value(serde_json::json!({"preview":"正文摘要"})).unwrap();
        assert_eq!(note.summary(), "正文摘要");
        note.title = "便签标题".into();
        let saved = serde_json::to_vec(&note).unwrap();
        let mut reopened: Note = serde_json::from_slice(&saved).unwrap();
        assert_eq!(reopened.summary(), "便签标题");
        reopened.title.clear();
        assert_eq!(reopened.summary(), "正文摘要");
    }

    #[test]
    fn migration_preserves_documents_and_images_after_restart() {
        let old = tempfile::tempdir().unwrap();
        let volume = std::env::var_os("DSTICKY_TEST_VOLUME")
            .map(PathBuf::from)
            .unwrap_or_else(std::env::temp_dir);
        let parent = tempfile::tempdir_in(volume).unwrap();
        let store = Store::open(old.path().to_owned()).unwrap();
        let note = Note {
            preview: "迁移验证".into(),
            ..Default::default()
        };
        let image = PathBuf::from("attachments")
            .join(&note.id)
            .join("example.png");
        fs::create_dir_all(old.path().join(&image).parent().unwrap()).unwrap();
        fs::write(old.path().join(&image), b"image content").unwrap();
        store
            .update(|data| {
                data.notes.push(note.clone());
                Ok(())
            })
            .unwrap();
        assert!(store.relocate(old.path()).is_err());
        let root = store.relocate(parent.path()).unwrap();
        assert_eq!(fs::read(root.join(&image)).unwrap(), b"image content");
        assert!(!old.path().join("notes.json").exists());
        drop(store);
        let reopened = Store::open(old.path().to_owned()).unwrap();
        reopened
            .update(|data| {
                assert_eq!(data.note(&note.id)?.preview, "迁移验证");
                data.note_mut(&note.id)?.preview = "再次保存".into();
                Ok(())
            })
            .unwrap();
        assert!(fs::read_to_string(root.join("notes.json"))
            .unwrap()
            .contains("再次保存"));
        let occupied = tempfile::tempdir().unwrap();
        fs::create_dir(occupied.path().join("DNote 便签")).unwrap();
        assert!(reopened.relocate(occupied.path()).is_err());
        fs::remove_file(root.join("notes.json")).unwrap();
        assert!(Store::open(old.path().to_owned()).is_err());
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

const ATTACHMENT_ORIGIN: &str = "http://attachment.localhost";

pub fn write_image(root: &Path, id: &str, bytes: &[u8]) -> Result<String> {
    if bytes.len() > MAX_IMAGE_BYTES {
        return Err("图片不能超过 10 MB".into());
    }
    let ext = image_extension(bytes).ok_or("请选择 PNG、JPEG、WebP 或 GIF 图片")?;
    let id = Uuid::parse_str(id).map_err(err)?.to_string();
    let path = root.join("attachments").join(&id);
    fs::create_dir_all(&path).map_err(err)?;
    let name = format!("{}.{ext}", Uuid::new_v4());
    atomic_write(&path.join(&name), bytes)?;
    Ok(format!("{ATTACHMENT_ORIGIN}/{id}/{name}"))
}

pub fn copy_document_images(root: &Path, doc: &mut Value, id: &str) -> Result<()> {
    if doc["type"] == "image" {
        if let Some(path) = doc["attrs"]["src"]
            .as_str()
            .and_then(|src| src.strip_prefix(ATTACHMENT_ORIGIN))
        {
            let (path, _) = attachment_path(root, path).ok_or("便签图片地址无效")?;
            let bytes = fs::read(path).map_err(|_| "便签图片已找不到".to_owned())?;
            doc["attrs"]["src"] = Value::String(write_image(root, id, &bytes)?);
        }
    }
    if let Some(children) = doc.get_mut("content").and_then(Value::as_array_mut) {
        for child in children {
            copy_document_images(root, child, id)?;
        }
    }
    Ok(())
}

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

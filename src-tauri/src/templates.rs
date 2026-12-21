use std::fs;

use serde::Serialize;
use serde_json::{json, Value};
use tauri::{AppHandle, Emitter, Manager, State, WebviewWindow};
use uuid::Uuid;

use crate::create_note;
use crate::store::{
    copy_document_images, document_text, err, Color, Note, NoteTemplate, Result, Store,
};

const BUILT_INS: [(&str, &str, &str); 3] = [
    ("daily", "今日三件事", "从三项待办开始"),
    ("meeting", "会议记录", "会议要点和后续待办"),
    ("checklist", "临时清单", "随手列一张待办清单"),
];

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TemplateEntry {
    id: String,
    name: String,
    description: String,
    built_in: bool,
}

fn task_list(count: usize) -> Value {
    let items = vec![
        json!({"type":"taskItem","attrs":{"checked":false},"content":[{"type":"paragraph"}]});
        count
    ];
    json!({"type":"taskList","content":items})
}

fn built_in_note(id: &str) -> Option<Note> {
    let title = BUILT_INS.iter().find(|(key, _, _)| id == *key)?.1;
    let heading = |text: &str| json!({"type":"heading","attrs":{"level":2},"content":[{"type":"text","text":text}]});
    let (color, blocks) = match id {
        "daily" => (Color::Yellow, vec![task_list(3)]),
        "meeting" => (
            Color::Blue,
            vec![
                heading("会议要点"),
                json!({"type":"paragraph"}),
                heading("后续待办"),
                task_list(1),
            ],
        ),
        _ => (Color::Mint, vec![task_list(2)]),
    };
    let doc = json!({"type":"doc","content":blocks});
    Some(Note {
        title: title.into(),
        preview: document_text(&doc),
        doc,
        color,
        ..Default::default()
    })
}

#[tauri::command]
pub fn list_templates(store: State<'_, Store>) -> Vec<TemplateEntry> {
    let mut templates: Vec<_> = BUILT_INS
        .iter()
        .map(|(id, name, description)| TemplateEntry {
            id: (*id).into(),
            name: (*name).into(),
            description: (*description).into(),
            built_in: true,
        })
        .collect();
    store.read(|data| {
        templates.extend(data.templates.iter().rev().map(|template| TemplateEntry {
            id: template.id.clone(),
            name: template.name.clone(),
            description: document_text(&template.doc).chars().take(76).collect(),
            built_in: false,
        }))
    });
    templates
}

#[tauri::command]
pub async fn save_template(window: WebviewWindow, id: String, name: String) -> Result<()> {
    if window.label() != format!("note-{id}") {
        return Err("请在这张便签中保存模板".into());
    }
    let name = name.trim();
    if name.is_empty() || name.chars().count() > 48 {
        return Err("模板名称需要 1 到 48 个字符".into());
    }
    let store = window.state::<Store>();
    let template_id = Uuid::new_v4().to_string();
    store.with_new_attachments(&template_id, |data, root| {
        if data
            .templates
            .iter()
            .any(|item| item.name.eq_ignore_ascii_case(name))
        {
            return Err("已存在同名模板".into());
        }
        let note = data.note(&id)?;
        let mut doc = note.doc.clone();
        copy_document_images(root, &mut doc, &template_id)?;
        let template = NoteTemplate {
            id: template_id.clone(),
            name: name.into(),
            title: note.title.clone(),
            doc,
            color: note.color,
            custom_color: note.custom_color.clone(),
            font_family: note.font_family.clone(),
        };
        data.templates.push(template);
        Ok(())
    })?;
    let _ = window.emit_to("templates", "templates-changed", ());
    Ok(())
}

#[tauri::command]
pub async fn create_from_template(app: AppHandle, id: String) -> Result<()> {
    let mut note = if let Some(note) = built_in_note(&id) {
        note
    } else {
        let store = app.state::<Store>();
        let template = store
            .read(|data| data.templates.iter().find(|item| item.id == id).cloned())
            .ok_or("模板已删除")?;
        Note {
            title: if template.title.is_empty() {
                template.name
            } else {
                template.title
            },
            preview: document_text(&template.doc).chars().take(500).collect(),
            doc: template.doc,
            color: template.color,
            custom_color: template.custom_color,
            font_family: template.font_family,
            ..Default::default()
        }
    };
    reset_tasks(&mut note.doc);
    create_note(&app, note, None)
}

fn reset_tasks(node: &mut Value) {
    if node["type"] == "taskItem" {
        node["attrs"]["checked"] = Value::Bool(false);
    }
    if let Some(children) = node.get_mut("content").and_then(Value::as_array_mut) {
        for child in children {
            reset_tasks(child);
        }
    }
}

#[tauri::command]
pub async fn delete_template(window: WebviewWindow, id: String) -> Result<()> {
    if window.label() != "templates" {
        return Err("请在模板列表中删除模板".into());
    }
    let id = Uuid::parse_str(&id).map_err(err)?.to_string();
    let store = window.state::<Store>();
    store.update(|data| {
        let index = data
            .templates
            .iter()
            .position(|template| template.id == id)
            .ok_or("模板已删除")?;
        data.templates.remove(index);
        Ok(())
    })?;
    let root = store.root.read().unwrap();
    if let Err(error) = fs::remove_dir_all(root.join("attachments").join(id)) {
        if error.kind() != std::io::ErrorKind::NotFound {
            let _ = window.emit("app-error", err(error));
        }
    }
    let _ = window.emit_to("templates", "templates-changed", ());
    Ok(())
}

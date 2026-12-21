use serde::{Deserialize, Serialize};
use tauri::State;

use crate::store::{document_text, Color, Store};

#[derive(Deserialize, Default)]
#[serde(rename_all = "camelCase")]
pub enum Scope {
    #[default]
    All,
    Active,
    Archived,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SearchResult {
    id: String,
    title: String,
    snippet: String,
    color: Color,
    custom_color: Option<String>,
    archived_at: Option<u64>,
}

fn snippet(text: &str, terms: &[String]) -> String {
    let lower = text.to_lowercase();
    let start = terms
        .iter()
        .filter_map(|term| lower.find(term))
        .min()
        .map_or(0, |byte| lower[..byte].chars().count().saturating_sub(24));
    let mut chars = text.chars().skip(start);
    let excerpt: String = chars.by_ref().take(126).collect();
    format!(
        "{}{excerpt}{}",
        if start > 0 { "…" } else { "" },
        if chars.next().is_some() { "…" } else { "" }
    )
}

#[tauri::command]
pub fn search_notes(store: State<'_, Store>, query: String, scope: Scope) -> Vec<SearchResult> {
    let terms: Vec<_> = query.split_whitespace().map(str::to_lowercase).collect();
    store.read(|data| {
        let mut notes: Vec<_> = data
            .notes
            .iter()
            .filter(|note| match scope {
                Scope::All => true,
                Scope::Active => note.archived_at.is_none(),
                Scope::Archived => note.archived_at.is_some(),
            })
            .collect();
        notes.sort_by_key(|note| std::cmp::Reverse(note.archived_at.unwrap_or(note.last_used)));
        notes
            .into_iter()
            .filter_map(|note| {
                let title = note.title.to_lowercase();
                let text = if terms.is_empty() {
                    note.preview.clone()
                } else {
                    document_text(&note.doc)
                };
                let lower = text.to_lowercase();
                terms
                    .iter()
                    .all(|term| title.contains(term) || lower.contains(term))
                    .then(|| SearchResult {
                        id: note.id.clone(),
                        title: note.title.clone(),
                        snippet: snippet(&text, &terms),
                        color: note.color,
                        custom_color: note.custom_color.clone(),
                        archived_at: note.archived_at,
                    })
            })
            .take(60)
            .collect()
    })
}

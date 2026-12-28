use std::cmp::Ordering;
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone)]
pub struct PdfSource {
    pub path: PathBuf,
    pub title: String,
}

pub fn collect_sorted_pdfs(dir: &Path) -> Result<Vec<PdfSource>, String> {
    if !dir.is_dir() {
        return Err(format!("Folder does not exist: '{}'", dir.display()));
    }

    let mut pdfs = Vec::new();
    collect_recursive(dir, &mut pdfs)?;

    pdfs.sort_by(|a, b| {
        let na = a.path.file_name().and_then(|s| s.to_str()).unwrap_or("");
        let nb = b.path.file_name().and_then(|s| s.to_str()).unwrap_or("");
        natural_cmp(na, nb)
    });

    Ok(pdfs)
}

fn collect_recursive(dir: &Path, out: &mut Vec<PdfSource>) -> Result<(), String> {
    let entries = fs::read_dir(dir)
        .map_err(|e| format!("Failed to read folder '{}': {e}", dir.display()))?;

    for entry in entries.flatten() {
        let path = entry.path();
        let Some(name) = path.file_name().and_then(|s| s.to_str()) else {
            continue;
        };
        if name.starts_with('.') {
            continue;
        }
        if path.is_dir() {
            collect_recursive(&path, out)?;
        } else if path.is_file() {
            let is_pdf = path
                .extension()
                .and_then(|e| e.to_str())
                .map(|e| e.eq_ignore_ascii_case("pdf"))
                .unwrap_or(false);
            if is_pdf {
                let stem = path
                    .file_stem()
                    .and_then(|s| s.to_str())
                    .unwrap_or("Slide")
                    .replace('_', " ")
                    .trim()
                    .to_string();
                out.push(PdfSource {
                    path,
                    title: if stem.is_empty() {
                        "Slide".to_string()
                    } else {
                        stem
                    },
                });
            }
        }
    }

    Ok(())
}

/// Natural comparison so `A2_Plan.pdf` comes before `A10_Plan.pdf`.
pub fn natural_cmp(a: &str, b: &str) -> Ordering {
    let mut ia = a.chars().peekable();
    let mut ib = b.chars().peekable();

    loop {
        match (ia.peek(), ib.peek()) {
            (None, None) => return Ordering::Equal,
            (None, Some(_)) => return Ordering::Less,
            (Some(_), None) => return Ordering::Greater,
            (Some(&ca), Some(&cb)) => {
                if ca.is_ascii_digit() && cb.is_ascii_digit() {
                    let na = take_number(&mut ia);
                    let nb = take_number(&mut ib);
                    match na.cmp(&nb) {
                        Ordering::Equal => continue,
                        ord => return ord,
                    }
                } else {
                    ia.next();
                    ib.next();
                    let la = ca.to_ascii_lowercase();
                    let lb = cb.to_ascii_lowercase();
                    match la.cmp(&lb) {
                        Ordering::Equal => continue,
                        ord => return ord,
                    }
                }
            }
        }
    }
}

fn take_number<I: Iterator<Item = char>>(iter: &mut std::iter::Peekable<I>) -> u64 {
    let mut val = 0u64;
    while let Some(&c) = iter.peek() {
        if let Some(d) = c.to_digit(10) {
            val = val.saturating_mul(10).saturating_add(d as u64);
            iter.next();
        } else {
            break;
        }
    }
    val
}

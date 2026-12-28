use std::fs;
use std::sync::Arc;

use hayro::{render, InterpreterSettings, Pdf, RenderSettings};
use rayon::prelude::*;

use crate::scanner::PdfSource;

#[derive(Debug, Clone)]
pub struct RenderedSlide {
    pub title: String,
    pub png_bytes: Vec<u8>,
    pub width_px: u32,
    pub height_px: u32,
}

pub fn render_all_pdfs(pdfs: &[PdfSource], dpi: f32) -> Result<Vec<RenderedSlide>, String> {
    let scale = (dpi / 72.0).clamp(1.0, 4.0);

    let per_pdf: Vec<Result<Vec<RenderedSlide>, String>> = pdfs
        .par_iter()
        .map(|src| render_single_pdf(src, scale))
        .collect();

    let mut all = Vec::new();
    for res in per_pdf {
        all.extend(res?);
    }
    Ok(all)
}

fn render_single_pdf(src: &PdfSource, scale: f32) -> Result<Vec<RenderedSlide>, String> {
    let bytes = fs::read(&src.path)
        .map_err(|e| format!("Failed reading '{}': {e}", src.path.display()))?;
    let data = Arc::new(bytes);
    let pdf = Pdf::new(data).map_err(|e| {
        format!(
            "Failed parsing PDF '{}': {e:?}",
            src.path.display()
        )
    })?;

    let pages = pdf.pages();
    let total = pages.len();
    let interpreter_settings = InterpreterSettings::default();
    let render_settings = RenderSettings {
        x_scale: scale,
        y_scale: scale,
        ..Default::default()
    };

    let mut out = Vec::with_capacity(total);
    for (idx, page) in pages.iter().enumerate() {
        let pixmap = render(page, &interpreter_settings, &render_settings);
        let width_px = pixmap.width() as u32;
        let height_px = pixmap.height() as u32;
        let png_bytes = pixmap.take_png();

        let title = if total > 1 {
            format!("{} ({}/{})", src.title, idx + 1, total)
        } else {
            src.title.clone()
        };

        out.push(RenderedSlide {
            title,
            png_bytes,
            width_px,
            height_px,
        });
    }

    Ok(out)
}

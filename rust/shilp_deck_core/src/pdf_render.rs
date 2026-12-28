use std::fs;
use std::io::Cursor;
use std::sync::Arc;

use hayro::{render, InterpreterSettings, Pdf, RenderSettings};
use image::codecs::jpeg::JpegEncoder;
use image::ColorType;
use rayon::prelude::*;

use crate::scanner::PdfSource;

const JPEG_QUALITY: u8 = 90;

#[derive(Debug, Clone)]
pub struct RenderedSlide {
    pub title: String,
    pub image_bytes: Vec<u8>,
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
        let rgba = pixmap.data_as_u8_slice();

        // Convert premultiplied RGBA8 (already composited over white by hayro) to RGB8 for JPEG.
        let mut rgb = Vec::with_capacity((width_px as usize) * (height_px as usize) * 3);
        for px in rgba.chunks_exact(4) {
            rgb.push(px[0]);
            rgb.push(px[1]);
            rgb.push(px[2]);
        }

        let mut image_bytes = Vec::new();
        {
            let mut cursor = Cursor::new(&mut image_bytes);
            let mut encoder = JpegEncoder::new_with_quality(&mut cursor, JPEG_QUALITY);
            encoder
                .encode(&rgb, width_px, height_px, ColorType::Rgb8.into())
                .map_err(|e| format!("JPEG encode error: {e}"))?;
        }

        let title = if total > 1 {
            format!("{} ({}/{})", src.title, idx + 1, total)
        } else {
            src.title.clone()
        };

        out.push(RenderedSlide {
            title,
            image_bytes,
            width_px,
            height_px,
        });
    }

    Ok(out)
}

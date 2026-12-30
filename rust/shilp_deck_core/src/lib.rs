pub mod ffi;
pub mod pptx;
pub mod pdf_render;
pub mod scanner;

use std::path::{Path, PathBuf};

#[derive(Debug, Clone)]
pub struct BuildReport {
    pub pdf_count: usize,
    pub slide_count: usize,
    pub output_path: PathBuf,
}

/// Builds an editable `.pptx` deck from all PDFs in `pdf_dir` (cross-platform).
pub fn build_pptx_from_folder(
    pdf_dir: &Path,
    out_pptx: &Path,
    dpi: f32,
) -> Result<BuildReport, String> {
    let pdfs = scanner::collect_sorted_pdfs(pdf_dir)?;
    if pdfs.is_empty() {
        return Err(format!(
            "No PDF files found in '{}'. Make sure your 'Keynote' publisher set exports PDFs.",
            pdf_dir.display()
        ));
    }

    let rendered_slides = pdf_render::render_all_pdfs(&pdfs, dpi)?;
    if rendered_slides.is_empty() {
        return Err("Published PDFs contained 0 renderable pages.".to_string());
    }

    pptx::write_editable_pptx(out_pptx, &rendered_slides)?;

    Ok(BuildReport {
        pdf_count: pdfs.len(),
        slide_count: rendered_slides.len(),
        output_path: out_pptx.to_path_buf(),
    })
}

/// Runs `ArchicadToKeynote.applescript` on macOS via `osascript`.
#[cfg(target_os = "macos")]
pub fn run_keynote_applescript(
    pdf_dir: &Path,
    resources_dir: Option<&Path>,
    out_path: Option<&Path>,
    format: Option<&str>,
) -> Result<(), String> {
    let script_path = resolve_applescript(resources_dir)?;
    let mut cmd = std::process::Command::new("osascript");
    cmd.arg(&script_path).arg(pdf_dir);
    if let Some(out) = out_path {
        cmd.arg(out);
        if let Some(fmt) = format {
            cmd.arg(fmt);
        }
    }
    let output = cmd
        .output()
        .map_err(|e| format!("Failed to launch osascript: {e}"))?;

    if output.status.success() {
        return Ok(());
    }

    let stderr = String::from_utf8_lossy(&output.stderr).trim().to_string();
    if stderr.contains("-1743")
        || stderr.to_lowercase().contains("not authorized")
        || stderr.to_lowercase().contains("not permitted")
    {
        return Err(
            "macOS blocked Archicad from controlling Keynote.\n\nOpen System Settings -> Privacy & Security -> Automation, enable Keynote under Archicad, and try again."
                .to_string(),
        );
    }

    Err(if stderr.is_empty() {
        format!("Keynote script exited with status {}.", output.status)
    } else {
        format!("Keynote script failed: {stderr}")
    })
}

#[cfg(target_os = "macos")]
fn resolve_applescript(resources_dir: Option<&Path>) -> Result<PathBuf, String> {
    if let Some(dir) = resources_dir {
        let candidate = dir.join("ArchicadToKeynote.applescript");
        if candidate.is_file() {
            return Ok(candidate);
        }
    }
    let fallback = PathBuf::from("ArchicadToKeynote.applescript");
    if fallback.is_file() {
        return Ok(fallback);
    }
    Err("Bundled ArchicadToKeynote.applescript was not found in the add-on Resources folder.".to_string())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::cmp::Ordering;

    #[test]
    fn natural_sort_keeps_layout_numbers_in_order() {
        assert_eq!(scanner::natural_cmp("A2_Plan.pdf", "A10_Plan.pdf"), Ordering::Less);
        assert_eq!(scanner::natural_cmp("01_Cover.pdf", "02_Plan.pdf"), Ordering::Less);
    }

    #[test]
    fn write_editable_pptx_produces_valid_openxml_zip() {
        let dir = std::env::temp_dir().join("shilp_deck_test_pptx");
        let _ = fs_clean_and_create(&dir);
        let out = dir.join("test_deck.pptx");

        let slides = vec![pdf_render::RenderedSlide {
            title: "A1.01 Ground & First Floor <Test>".to_string(),
            image_bytes: vec![0xFF, 0xD8, 0xFF, 0xE0],
            width_px: 1920,
            height_px: 1080,
        }];

        pptx::write_editable_pptx(&out, &slides).expect("write pptx");
        assert!(out.is_file());

        let file = std::fs::File::open(&out).expect("open zip");
        let mut archive = zip::ZipArchive::new(file).expect("valid zip");
        assert!(archive.by_name("[Content_Types].xml").is_ok());
        assert!(archive.by_name("ppt/presentation.xml").is_ok());
        assert!(archive.by_name("ppt/slides/slide1.xml").is_ok());
        assert!(archive.by_name("ppt/media/slide1.jpg").is_ok());

        let _ = std::fs::remove_dir_all(&dir);
    }

    fn fs_clean_and_create(dir: &Path) -> std::io::Result<()> {
        if dir.exists() {
            std::fs::remove_dir_all(dir)?;
        }
        std::fs::create_dir_all(dir)
    }
}

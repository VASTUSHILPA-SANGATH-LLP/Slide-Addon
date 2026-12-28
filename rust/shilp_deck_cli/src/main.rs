use std::path::PathBuf;
use std::process;

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.is_empty() || args.iter().any(|a| a == "-h" || a == "--help") {
        eprintln!("Usage: shilp-deck <pdf_folder> [output.pptx] [--dpi <150>]");
        process::exit(if args.is_empty() { 1 } else { 0 });
    }

    let pdf_dir = PathBuf::from(&args[0]);
    let mut out_pptx: Option<PathBuf> = None;
    let mut dpi: f32 = 150.0;

    let mut i = 1;
    while i < args.len() {
        if args[i] == "--dpi" && i + 1 < args.len() {
            if let Ok(parsed) = args[i + 1].parse::<f32>() {
                dpi = parsed;
            }
            i += 2;
        } else if out_pptx.is_none() {
            out_pptx = Some(PathBuf::from(&args[i]));
            i += 1;
        } else {
            i += 1;
        }
    }

    let out_path = out_pptx.unwrap_or_else(|| pdf_dir.join("Archicad_Deck.pptx"));
    match shilp_deck_core::build_pptx_from_folder(&pdf_dir, &out_path, dpi) {
        Ok(report) => {
            println!(
                "Created {} ({} slides from {} PDFs)",
                report.output_path.display(),
                report.slide_count,
                report.pdf_count
            );
        }
        Err(e) => {
            eprintln!("Error: {e}");
            process::exit(1);
        }
    }
}

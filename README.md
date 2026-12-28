# Send to Keynote (Archicad Add-On + Rust Deck Core)

One menu item inside Archicad (**Tools -> Send to Keynote...**) that publishes your **Keynote** Publisher Set to a temporary folder and opens an editable slide deck:

- **macOS (`.bundle`):** Bundles `ArchicadToKeynote.applescript` and opens **Keynote** with one 16:9 slide per PDF page — every drawing and title box stays unlocked, movable, resizable, and croppable.
- **Windows (`.apx`):** Uses a pure-Rust parallel PDF renderer (`hayro` + `rayon`) and OpenXML generator (`shilp_deck_core`) to build an editable **PowerPoint (`.pptx`)** deck and opens it automatically.
- **Standalone CLI (`shilp-deck`):** Convert any folder of exported Archicad PDFs into an editable `.pptx` directly from the terminal.

## How Architects Use It

1. Download the release `.zip` for your OS (**macOS** or **Windows**) and Archicad version (**25–29**).
2. Extract and load `SendToKeynote.bundle` (Mac) or `SendToKeynote.apx` (Windows) via **Options -> Add-On Manager** in Archicad.
3. In **Organizer -> Publisher Sets**, create a set named **`Keynote`** containing your layouts with **PDF** as the output format (once per project).
4. Click **Tools -> Send to Keynote...**.

## Local Build & CLI

### Rust Core & CLI (`shilp-deck`)
```bash
cd rust
cargo test --workspace
cargo build --release --bin shilp-deck
./target/release/shilp-deck path/to/exported_pdfs output_deck.pptx --dpi 150
```

### Full Archicad Add-On (CMake + Rust)
Requires Visual Studio 2019/2022 (Windows) or Xcode (macOS), CMake 3.19+, Python 3.10+, and Rust (`aarch64-apple-darwin` + `x86_64-apple-darwin` targets on macOS):
```bash
python Tools/BuildAddOn.py --configFile config.json --acVersion 27 --buildConfig RelWithDebInfo --package
```

## GitHub Actions (Automated Mac + Windows Builds)
- [build.yml](.github/workflows/build.yml): Runs Rust unit tests and builds `.bundle` (macOS) and `.apx` (Windows) for Archicad 25–29 on every push to `main`.
- [release.yml](.github/workflows/release.yml): Packages and publishes `.zip` installers on `v*` tags.

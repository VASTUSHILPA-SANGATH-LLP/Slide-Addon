#ifndef SHILP_DECK_H
#define SHILP_DECK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Converts a folder of published Archicad PDFs into an editable deck:
 * - On macOS: invokes ArchicadToKeynote.applescript via osascript (opens Keynote).
 * - On Windows: renders each PDF page to a high-res PNG and writes an editable .pptx file at out_pptx_path, then opens it.
 *
 * Returns 0 on success, non-zero on failure (with UTF-8 error message written to err_buf).
 */
int32_t shilp_deck_build_from_folder(
    const char* pdf_dir,
    const char* out_pptx_path,
    const char* resources_dir,
    char* err_buf,
    size_t err_buf_len
);

#ifdef __cplusplus
}
#endif

#endif // SHILP_DECK_H

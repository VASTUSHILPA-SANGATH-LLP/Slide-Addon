use std::ffi::CStr;
use std::os::raw::c_char;
use std::path::Path;

fn write_err(err_buf: *mut c_char, err_buf_len: usize, msg: &str) {
    if err_buf.is_null() || err_buf_len == 0 {
        return;
    }
    let bytes = msg.as_bytes();
    let copy_len = bytes.len().min(err_buf_len - 1);
    unsafe {
        std::ptr::copy_nonoverlapping(bytes.as_ptr(), err_buf as *mut u8, copy_len);
        *err_buf.add(copy_len) = 0;
    }
}

unsafe fn read_c_str(ptr: *const c_char) -> Option<String> {
    if ptr.is_null() {
        return None;
    }
    CStr::from_ptr(ptr).to_str().ok().map(|s| s.to_string())
}

#[no_mangle]
pub unsafe extern "C" fn shilp_deck_build_from_folder(
    pdf_dir: *const c_char,
    out_pptx_path: *const c_char,
    resources_dir: *const c_char,
    err_buf: *mut c_char,
    err_buf_len: usize,
) -> i32 {
    let Some(pdf_dir_str) = read_c_str(pdf_dir) else {
        write_err(err_buf, err_buf_len, "Invalid PDF folder path.");
        return 1;
    };
    let pdf_path = Path::new(&pdf_dir_str);

    #[cfg(target_os = "macos")]
    {
        let res_str = read_c_str(resources_dir);
        let res_path = res_str.as_deref().map(Path::new);
        match crate::run_keynote_applescript(pdf_path, res_path, None, None) {
            Ok(()) => return 0,
            Err(e) => {
                write_err(err_buf, err_buf_len, &e);
                return 2;
            }
        }
    }

    #[cfg(not(target_os = "macos"))]
    {
        let _ = resources_dir;
        let out_str = read_c_str(out_pptx_path)
            .unwrap_or_else(|| pdf_path.join("Archicad_Deck.pptx").display().to_string());
        let out_path = Path::new(&out_str);

        match crate::build_pptx_from_folder(pdf_path, out_path, 150.0) {
            Ok(_report) => {
                #[cfg(target_os = "windows")]
                {
                    let _ = std::process::Command::new("cmd")
                        .args(["/C", "start", "", &out_path.display().to_string()])
                        .spawn();
                }
                0
            }
            Err(e) => {
                write_err(err_buf, err_buf_len, &e);
                3
            }
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn shilp_deck_export_silent(
    pdf_dir: *const c_char,
    out_path: *const c_char,
    format: *const c_char,
    resources_dir: *const c_char,
    err_buf: *mut c_char,
    err_buf_len: usize,
) -> i32 {
    let Some(pdf_dir_str) = read_c_str(pdf_dir) else {
        write_err(err_buf, err_buf_len, "Invalid source folder path.");
        return 1;
    };
    let Some(out_str) = read_c_str(out_path) else {
        write_err(err_buf, err_buf_len, "Invalid output file path.");
        return 1;
    };
    let fmt_str = read_c_str(format).unwrap_or_else(|| "pptx".to_string());
    let pdf_path = Path::new(&pdf_dir_str);
    let target_path = Path::new(&out_str);

    #[cfg(target_os = "macos")]
    {
        let res_str = read_c_str(resources_dir);
        let res_path = res_str.as_deref().map(Path::new);
        match crate::run_keynote_applescript(pdf_path, res_path, Some(target_path), Some(&fmt_str)) {
            Ok(()) => 0,
            Err(e) => {
                write_err(err_buf, err_buf_len, &e);
                2
            }
        }
    }

    #[cfg(not(target_os = "macos"))]
    {
        let _ = (resources_dir, fmt_str);
        match crate::build_pptx_from_folder(pdf_path, target_path, 150.0) {
            Ok(_report) => 0,
            Err(e) => {
                write_err(err_buf, err_buf_len, &e);
                3
            }
        }
    }
}

//! Root matching and revision tracking, confined to the Nautilus main context.
use std::{cell::RefCell, ffi::{c_char, CStr}, path::PathBuf};
#[derive(Default)]
struct Roots { revision: Option<u64>, paths: Vec<PathBuf> }
thread_local! { static ROOTS: RefCell<Roots> = RefCell::new(Roots::default()); }
#[no_mangle]
pub extern "C" fn ds_reset() { ROOTS.with(|r| *r.borrow_mut() = Roots::default()); }
/// The adapter supplies a valid, null-terminated array of UTF-8 C strings.
#[no_mangle]
pub unsafe extern "C" fn ds_replace(revision: u64, paths: *const *const c_char) -> bool {
    if paths.is_null() { return false; }
    let mut next = Vec::new();
    let mut p = paths;
    while !(*p).is_null() {
        if let Ok(s) = CStr::from_ptr(*p).to_str() {
            let path = PathBuf::from(s);
            if path.is_absolute() && !next.contains(&path) { next.push(path); }
        }
        p = p.add(1);
    }
    ROOTS.with(|r| {
        let mut r = r.borrow_mut();
        if r.revision.is_some_and(|old| revision < old) { return false; }
        r.revision = Some(revision);
        r.paths = next;
        true
    })
}
/// The adapter supplies a valid NUL-terminated path or null.
#[no_mangle]
pub unsafe extern "C" fn ds_is_root(path: *const c_char) -> bool {
    if path.is_null() { return false; }
    let Ok(s) = CStr::from_ptr(path).to_str() else { return false; };
    ROOTS.with(|r| r.borrow().paths.iter().any(|p| p == std::path::Path::new(s)))
}
#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::CString;
    #[test]
    fn exact_roots_and_revisions() {
        ds_reset();
        let root = CString::new("/home/test/Drive").unwrap();
        let child = CString::new("/home/test/Drive/file").unwrap();
        let list = [root.as_ptr(), std::ptr::null()];
        unsafe {
            assert!(ds_replace(5, list.as_ptr()));
            assert!(ds_is_root(root.as_ptr()));
            assert!(!ds_is_root(child.as_ptr()));
            assert!(!ds_replace(4, [std::ptr::null()].as_ptr()));
            ds_reset();
            assert!(!ds_is_root(root.as_ptr()));
        }
    }
}

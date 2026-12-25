//! Folder icon with the logo of a service, drawn over the folder of the current icon theme.
use std::ffi::{c_char, CStr, CString};
/// Logos indexed by the provider id that DriveSync publishes.
const LOGOS: [(&str, &str); 3] = [
    ("google", include_str!("providers/google.svg")),
    ("dropbox", include_str!("providers/dropbox.svg")),
    ("onedrive", include_str!("providers/onedrive.svg")),
];
/// The logo sits on the front of the folder, slightly below the middle of the icon.
const PLACE: &str = r#"<svg x="36" y="49" width="56" height="56" "#;

/// `folder` is the theme's icon as a data URI.
fn compose(provider: &str, folder: &str) -> Option<String> {
    let (_, logo) = LOGOS.iter().find(|(id, _)| *id == provider)?;
    if folder.contains(['"', '<', '&']) { return None; }
    Some(format!(
        r#"<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 128 128"><image width="128" height="128" href="{folder}"/>{}</svg>"#,
        logo.trim().replacen("<svg ", PLACE, 1)
    ))
}
/// Null when the provider has no logo. The adapter supplies valid NUL-terminated strings and
/// releases the result with `ds_free`.
#[no_mangle]
pub unsafe extern "C" fn ds_folder_icon(provider: *const c_char, folder: *const c_char) -> *mut c_char {
    if provider.is_null() || folder.is_null() { return std::ptr::null_mut(); }
    let (Ok(provider), Ok(folder)) = (CStr::from_ptr(provider).to_str(), CStr::from_ptr(folder).to_str()) else { return std::ptr::null_mut(); };
    compose(provider, folder).and_then(|icon| CString::new(icon).ok()).map_or(std::ptr::null_mut(), CString::into_raw)
}
/// Accepts null or a string returned by `ds_folder_icon`.
#[no_mangle]
pub unsafe extern "C" fn ds_free(value: *mut c_char) {
    if !value.is_null() { drop(CString::from_raw(value)); }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn every_logo_is_placed_over_the_folder() {
        for (provider, _) in LOGOS {
            let icon = compose(provider, "data:image/png;base64,AAAA").unwrap();
            assert!(icon.contains(r#"href="data:image/png;base64,AAAA""#));
            assert_eq!(icon.matches(PLACE).count(), 1);
            assert_eq!(icon.matches("<svg ").count(), 2);
            assert_eq!(icon.matches("</svg>").count(), 2);
        }
    }
    #[test]
    fn unknown_providers_and_unsafe_references_have_no_icon() {
        assert!(compose("other", "data:,").is_none());
        assert!(compose("google", "x\"/><script>").is_none());
    }
}

//! Folder icon with the logo of a service, drawn over the folder of the current icon theme.
use std::ffi::{c_char, CStr, CString};
/// Logos indexed by the provider id that DriveSync publishes.
const LOGOS: [(&str, &str); 3] = [
    ("google", include_str!("providers/google.svg")),
    ("dropbox", include_str!("providers/dropbox.svg")),
    ("onedrive", include_str!("providers/onedrive.svg")),
];
/// Position and size of the symbol that icon themes put on folders such as Documents.
const PLACE: &str = r#"<svg x="46" y="58" width="36" height="36""#;

/// `folder` is the theme's icon as a data URI and `color` is `#rrggbb`.
fn compose(provider: &str, folder: &str, color: &str) -> Option<String> {
    let (_, logo) = LOGOS.iter().find(|(id, _)| *id == provider)?;
    if [folder, color].iter().any(|value| value.contains(['"', '<', '&'])) { return None; }
    Some(format!(
        r#"<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 128 128"><image width="128" height="128" href="{folder}"/>{}</svg>"#,
        logo.trim().replacen("<svg", &format!(r#"{PLACE} fill="{color}""#), 1)
    ))
}

fn luminance(color: [u8; 3]) -> f64 {
    let [r, g, b] = color.map(|value| {
        let value = f64::from(value) / 255.0;
        if value <= 0.04045 { value / 12.92 } else { ((value + 0.055) / 1.055).powf(2.4) }
    });
    0.2126 * r + 0.7152 * g + 0.0722 * b
}
/// The back of the folder, as in the themes' own symbols, or a shade of the front when the two
/// are too similar for the logo to be seen.
fn logo_color(front: [u8; 3], back: [u8; 3]) -> [u8; 3] {
    let (a, b) = (luminance(front) + 0.05, luminance(back) + 0.05);
    if a.max(b) / a.min(b) >= 1.5 { return back; }
    if a < 0.15 { front.map(|value| value + (255 - value) / 2) } else { front.map(|value| (f64::from(value) * 0.6) as u8) }
}
/// Color of the logo as 0xRRGGBB, from the folder's front and back in the same form.
#[no_mangle]
pub extern "C" fn ds_logo_color(front: u32, back: u32) -> u32 {
    let split = |color: u32| [(color >> 16) as u8, (color >> 8) as u8, color as u8];
    let [r, g, b] = logo_color(split(front), split(back));
    u32::from_be_bytes([0, r, g, b])
}
/// Null when the provider has no logo. The adapter supplies valid NUL-terminated strings and
/// releases the result with `ds_free`.
#[no_mangle]
pub unsafe extern "C" fn ds_folder_icon(provider: *const c_char, folder: *const c_char, color: *const c_char) -> *mut c_char {
    let text = |value: *const c_char| if value.is_null() { None } else { CStr::from_ptr(value).to_str().ok() };
    let (Some(provider), Some(folder), Some(color)) = (text(provider), text(folder), text(color)) else { return std::ptr::null_mut(); };
    compose(provider, folder, color).and_then(|icon| CString::new(icon).ok()).map_or(std::ptr::null_mut(), CString::into_raw)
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
            let icon = compose(provider, "data:image/png;base64,AAAA", "#438de6").unwrap();
            assert!(icon.contains(r#"href="data:image/png;base64,AAAA""#));
            assert_eq!(icon.matches(PLACE).count(), 1);
            assert_eq!(icon.matches("fill=").count(), 1);
            assert!(icon.contains(r##"fill="#438de6""##));
            assert_eq!(icon.matches("<svg ").count(), 2);
            assert_eq!(icon.matches("</svg>").count(), 2);
        }
    }
    #[test]
    fn unknown_providers_and_unsafe_references_have_no_icon() {
        assert!(compose("other", "data:,", "#000000").is_none());
        assert!(compose("google", "x\"/><script>", "#000000").is_none());
    }
    #[test]
    fn logo_uses_the_back_of_the_folder_when_it_stands_out() {
        assert_eq!(ds_logo_color(0xa4caee, 0x438de6), 0x438de6);
        let similar = ds_logo_color(0x7fc4ef, 0x74b8e4);
        assert_eq!(similar, 0x4c758f);
        assert!(ds_logo_color(0x202020, 0x242424) > 0x808080);
    }
}

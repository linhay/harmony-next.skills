use core::ffi::c_void;
use std::sync::Mutex;

#[repr(C)]
pub struct NativeUiBridge {
    _private: [u8; 0],
}

unsafe extern "C" {
    fn native_ui_create(content: *mut c_void, bridge: *mut *mut NativeUiBridge) -> i32;
    fn native_ui_set_background(bridge: *mut NativeUiBridge, color: u32) -> i32;
    fn native_ui_destroy(bridge: *mut NativeUiBridge) -> i32;
}

static BRIDGE: Mutex<Option<usize>> = Mutex::new(None);

#[unsafe(no_mangle)]
pub unsafe extern "C" fn rust_ui_create(content: *mut c_void) -> i32 {
    if content.is_null() {
        return -1;
    }

    let mut guard = match BRIDGE.lock() {
        Ok(guard) => guard,
        Err(_) => return -2,
    };
    if guard.is_some() {
        return 0;
    }

    let mut bridge = core::ptr::null_mut();
    let status = unsafe { native_ui_create(content, &mut bridge) };
    if status != 0 || bridge.is_null() {
        return if status == 0 { -3 } else { status };
    }

    let status = unsafe { native_ui_set_background(bridge, 0xff1f2937) };
    if status != 0 {
        unsafe { native_ui_destroy(bridge) };
        return status;
    }

    *guard = Some(bridge as usize);
    0
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn rust_ui_destroy() -> i32 {
    let mut guard = match BRIDGE.lock() {
        Ok(guard) => guard,
        Err(_) => return -2,
    };
    let Some(raw) = guard.take() else {
        return 0;
    };
    unsafe { native_ui_destroy(raw as *mut NativeUiBridge) }
}

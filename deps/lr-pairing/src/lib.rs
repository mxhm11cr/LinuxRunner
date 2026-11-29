// SPDX-License-Identifier: GPL-3.0-or-later
//
// On-device remote pairing (iOS 27+): LinuxRunner presents itself as a
// pairable host on the local network (the app publishes the Bonjour service
// with the name and TXT records below). iOS's Developer Mode settings connect
// to it, LinuxRunner shows the code that the user enters there, and the result
// is an RPPairing file that StikJIT uses through LocalDevVPN.
//
// Derived from Madeira's build/rppairing-ios/src/lib.rs
// (github.com/willfaust/madeira, GPL-3.0-or-later), pairing part only.
// C interface: app/LinuxRunner/LRPairing.h.

use std::ffi::{CStr, CString, c_char, c_void};
use std::net::{Ipv4Addr, TcpListener};
use std::ptr;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};

use idevice::remote_pairing::{PairableHost, PairableHostInfo, RpPairingFile, RpPairingSocket};
use tokio::sync::Notify;
use tokio::task::JoinSet;

const HOST_MODEL: &str = "Mac17,7";

pub struct LRPairing {
    port: u16,
    service_name: CString,
    txt: Vec<(CString, CString)>,
    listener: Mutex<Option<TcpListener>>,
    identity: Mutex<Option<(RpPairingFile, PairableHostInfo)>>,
    cancelled: AtomicBool,
    cancel: Notify,
}

pub type LRPairingPinCallback = Option<extern "C" fn(pin: *const c_char, context: *mut c_void)>;

#[derive(Clone, Copy)]
struct PinTarget {
    callback: LRPairingPinCallback,
    context: *mut c_void,
}
unsafe impl Send for PinTarget {}
unsafe impl Sync for PinTarget {}
impl PinTarget {
    fn show(&self, pin: String) {
        if let (Some(callback), Ok(pin)) = (self.callback, CString::new(pin)) {
            callback(pin.as_ptr(), self.context);
        }
    }
}

enum Failure {
    Cancelled,
    Error(String),
}

fn set_error(out: *mut *mut c_char, message: impl Into<Vec<u8>>) {
    if !out.is_null() {
        unsafe { *out = CString::new(message).unwrap_or_default().into_raw() };
    }
}

/// New host identity and a listener on all IPv4 interfaces; NULL with *error on failure.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_new(name: *const c_char, error: *mut *mut c_char) -> *mut LRPairing {
    if name.is_null() {
        set_error(error, "missing host name");
        return ptr::null_mut();
    }
    let name = match unsafe { CStr::from_ptr(name) }.to_str() {
        Ok(name) if !name.is_empty() => name.to_string(),
        _ => {
            set_error(error, "invalid host name");
            return ptr::null_mut();
        }
    };
    let listener = match TcpListener::bind((Ipv4Addr::UNSPECIFIED, 0)) {
        Ok(listener) => listener,
        Err(e) => {
            set_error(error, format!("could not open the pairing port: {e}"));
            return ptr::null_mut();
        }
    };
    let port = match listener.local_addr().and_then(|addr| listener.set_nonblocking(true).map(|_| addr.port())) {
        Ok(port) => port,
        Err(e) => {
            set_error(error, format!("could not open the pairing port: {e}"));
            return ptr::null_mut();
        }
    };
    let pairing_file = RpPairingFile::generate(&name);
    let host_info = PairableHostInfo::generate(&name, HOST_MODEL);
    let identifier = pairing_file.identifier.clone();
    let txt = host_info
        .mdns_txt_records(&identifier)
        .into_iter()
        .filter_map(|(k, v)| Some((CString::new(k).ok()?, CString::new(v).ok()?)))
        .collect();
    Box::into_raw(Box::new(LRPairing {
        port,
        service_name: CString::new(identifier).unwrap_or_default(),
        txt,
        listener: Mutex::new(Some(listener)),
        identity: Mutex::new(Some((pairing_file, host_info))),
        cancelled: AtomicBool::new(false),
        cancel: Notify::new(),
    }))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_port(session: *const LRPairing) -> u16 {
    unsafe { &*session }.port
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_service_name(session: *const LRPairing) -> *const c_char {
    unsafe { &*session }.service_name.as_ptr()
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_txt_count(session: *const LRPairing) -> usize {
    unsafe { &*session }.txt.len()
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_txt_key(session: *const LRPairing, index: usize) -> *const c_char {
    unsafe { &*session }.txt.get(index).map_or(ptr::null(), |(k, _)| k.as_ptr())
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_txt_value(session: *const LRPairing, index: usize) -> *const c_char {
    unsafe { &*session }.txt.get(index).map_or(ptr::null(), |(_, v)| v.as_ptr())
}

/// Blocks until paired (0), failed (1, *error set) or cancelled (2).
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_accept(
    session: *const LRPairing,
    pin_callback: LRPairingPinCallback,
    pin_context: *mut c_void,
    out_plist: *mut *mut u8,
    out_len: *mut usize,
    out_device_name: *mut *mut c_char,
    error: *mut *mut c_char,
) -> i32 {
    let session = unsafe { &*session };
    let listener = session.listener.lock().ok().and_then(|mut l| l.take());
    let identity = session.identity.lock().ok().and_then(|mut i| i.take());
    let (Some(listener), Some((pairing_file, host_info))) = (listener, identity) else {
        set_error(error, "this pairing session has already been used");
        return 1;
    };
    let runtime = match tokio::runtime::Builder::new_current_thread().enable_all().build() {
        Ok(runtime) => runtime,
        Err(e) => {
            set_error(error, format!("could not start the pairing runtime: {e}"));
            return 1;
        }
    };
    let target = PinTarget { callback: pin_callback, context: pin_context };
    match runtime.block_on(accept(session, listener, pairing_file, host_info, target)) {
        Ok((file, device_name)) => {
            let bytes = file.to_bytes().into_boxed_slice();
            if !out_len.is_null() {
                unsafe { *out_len = bytes.len() };
            }
            if !out_plist.is_null() {
                unsafe { *out_plist = Box::into_raw(bytes) as *mut u8 };
            }
            if !out_device_name.is_null() {
                unsafe { *out_device_name = CString::new(device_name).unwrap_or_default().into_raw() };
            }
            0
        }
        Err(Failure::Cancelled) => 2,
        Err(Failure::Error(message)) => {
            set_error(error, message);
            1
        }
    }
}

async fn attempt(
    stream: tokio::net::TcpStream,
    mut file: RpPairingFile,
    host_info: PairableHostInfo,
    target: PinTarget,
    pin_shown: Arc<AtomicBool>,
) -> Result<(RpPairingFile, String), idevice::IdeviceError> {
    let mut host = PairableHost::new(RpPairingSocket::new_device(stream), host_info);
    let peer = host
        .accept(&mut file, |pin| {
            pin_shown.store(true, Ordering::SeqCst);
            target.show(pin);
            async {}
        })
        .await?;
    Ok((file, peer.name))
}

async fn accept(
    session: &LRPairing,
    listener: TcpListener,
    pairing_file: RpPairingFile,
    host_info: PairableHostInfo,
    target: PinTarget,
) -> Result<(RpPairingFile, String), Failure> {
    let listener = tokio::net::TcpListener::from_std(listener)
        .map_err(|e| Failure::Error(format!("could not listen for the device: {e}")))?;
    let pin_shown = Arc::new(AtomicBool::new(false));
    // iOS may probe the service before the real attempt: failures before a
    // code was shown are ignored, the first failure after it is reported.
    let pair = async {
        let mut attempts = JoinSet::new();
        loop {
            tokio::select! {
                connection = listener.accept() => {
                    let (stream, _) = connection
                        .map_err(|e| Failure::Error(format!("could not accept the device's connection: {e}")))?;
                    attempts.spawn(attempt(stream, pairing_file.clone(), host_info.clone(), target, pin_shown.clone()));
                }
                Some(done) = attempts.join_next() => match done {
                    Ok(Ok(paired)) => return Ok(paired),
                    _ if !pin_shown.load(Ordering::SeqCst) => continue,
                    Ok(Err(e)) => return Err(Failure::Error(format!("pairing failed: {e}"))),
                    Err(e) => return Err(Failure::Error(format!("pairing failed: {e}"))),
                },
            }
        }
    };
    if session.cancelled.load(Ordering::SeqCst) {
        return Err(Failure::Cancelled);
    }
    tokio::select! {
        biased;
        _ = session.cancel.notified() => Err(Failure::Cancelled),
        result = pair => result,
    }
}

/// Ends a running or future accept with 2. Any thread.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_cancel(session: *const LRPairing) {
    let session = unsafe { &*session };
    session.cancelled.store(true, Ordering::SeqCst);
    session.cancel.notify_one();
}
/// Only after accept has returned (or was never called).
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_free(session: *mut LRPairing) {
    if !session.is_null() {
        drop(unsafe { Box::from_raw(session) });
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_bytes_free(bytes: *mut u8, len: usize) {
    if !bytes.is_null() {
        drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(bytes, len)) });
    }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn lr_pairing_string_free(string: *mut c_char) {
    if !string.is_null() {
        drop(unsafe { CString::from_raw(string) });
    }
}

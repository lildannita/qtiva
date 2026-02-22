// =============================================================================
// TYPE MAPPINGS BETWEEN RUST AND C++ (via flapigen)
// =============================================================================
// This file defines type conversion rules at the FFI boundary.
// flapigen reads it via merge_type_map() in build.rs.
//
// Each foreign_typemap! describes two directions:
//   => (r_type -> f_type): Rust RETURNS a value to C++ (return value)
//   <= (f_type -> r_type): C++ PASSES a value to Rust (function argument)
//
// r_type - "Rust-side type" (what Rust sees)
// f_type - "foreign-side type" (what C++ sees)
// i_type - intermediate C-compatible type through which data
//          crosses the FFI boundary (extern "C" functions can only
//          pass C-compatible types)
// =============================================================================


// =============================================================================
// QString <-> String (ownership transfer)
// =============================================================================
// Direction: Rust -> C++ (returning String from a Rust function)
//
// Chain:
//   Rust String -> CRustString (C-compatible struct: {data, len, capacity})
//     -> C++ receives CRustString
//     -> lambda converts to QString::fromUtf8(data, len)
//     -> calls crust_string_free() to free Rust memory
//
// CRustString is a struct built into flapigen. It contains a pointer
// to UTF-8 data, length and capacity. Rust allocates memory, C++ reads
// the data and must call crust_string_free() to deallocate.
//
// This is the only mapping where allocation happens. Used when
// Rust creates a NEW string.
// =============================================================================
foreign_typemap!(
    ($p:r_type) QString => CRustString {
        $out = CRustString::from_string($p);
    };
    ($p:f_type, req_modules = ["<QString>"]) => "QString" r#"
          [](auto v) -> QString {
             const auto qs = QString::fromUtf8(v.data, static_cast<int>(v.len));
             crust_string_free(v);
             return qs;
          }($p)
"#;
);


// =============================================================================
// 2. CUtf16View - passing QString from C++ to Rust
// =============================================================================
// QString stores data in UTF-16. To pass QString from C++ to Rust
// without extra copying, we pass a pointer to UTF-16 data and length.
// Rust then converts UTF-16 -> UTF-8 (String::from_utf16_lossy).
//
// Copying is unavoidable (UTF-16 -> UTF-8), but we avoid double
// copying: C++ doesn't convert to UTF-8 before passing.
// =============================================================================
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CUtf16View {
    data: *const ::std::os::raw::c_ushort,
    len: usize,
}

// Helper mapping: Rust c_ushort <-> C++ unsigned short.
// Needed by flapigen to know how to map CUtf16View fields.
foreign_typemap!(
    (r_type) ::std::os::raw::c_ushort;
    (f_type) "unsigned short";
);

// CUtf16View C-type definition for flapigen. define_c_type! generates
// a C header CUtf16View.h so C++ can use it.
foreign_typemap!(
    define_c_type!(
        module="CUtf16View.h";
        #[repr(C)]
        pub struct CUtf16View {
            data: *const ::std::os::raw::c_ushort,
            len: usize,
        }
    );
    (r_type) CUtf16View;
    (f_type) "CUtf16View";
);


// =============================================================================
// 3. const QString & -> String
// =============================================================================
// Direction: C++ -> Rust (function argument)
//
// Chain:
//   C++ const QString & -> take .constData() (UTF-16 pointer) and .size()
//     -> fill CUtf16View {data, len}
//     -> Rust receives CUtf16View
//     -> from_utf16_lossy() converts to String
//
// Used when C++ calls a Rust function with a QString argument.
// =============================================================================
foreign_typemap!(
    ($p:r_type) QString <= CUtf16View {
        $out = unsafe {
            let slice: &[u16] = ::std::slice::from_raw_parts($p.data, $p.len);
            String::from_utf16_lossy(slice)
        };
    };
    ($p:f_type, req_modules = ["<QString>"]) <= "const QString &" r#"
          $out;
          $out.data = static_cast<const ushort *>(static_cast<const void *>($p.constData()));
          $out.len = $p.size();
"#;
);


// =============================================================================
// 4. QRustStrView <-> &str (borrow without alloc)
// =============================================================================
// Direction: Rust -> C++
//
// Chain:
//   Rust &str -> CRustStrView (C-compatible: {data: *const c_char, len: usize})
//     -> C++ receives CRustStrView
//     -> QString::fromUtf8(data, len) - creates QString from UTF-8 data
//
// Unlike QString <-> String, there is NO allocation on the Rust side.
// Rust just passes a pointer to its internal data. C++ MUST use this
// pointer before the Rust object is destroyed.
//
// CRustStrView is a built-in flapigen struct.
//
// unique_prefix="/*&str*/" - a flapigen hack: allows distinguishing
// this mapping from others that also generate "QString" in C++.
// Without unique_prefix flapigen can't tell apart "return QString
// from String" vs "return QString from &str".
// =============================================================================
foreign_typemap!(
    ($p:r_type) QRustStrView => CRustStrView {
        $out = CRustStrView::from_str($p);
    };
    ($p:f_type, req_modules = ["<QString>"], unique_prefix="/*&str*/")
        => "/*&str*/QString" r#"
          QString::fromUtf8($p.data, static_cast<int>($p.len))
"#;
);


// =============================================================================
// 5. const QString & -> &str
// =============================================================================
// Direction: C++ -> Rust
//
// Chain:
//   C++ const QString & -> .toUtf8() -> QByteArray (into a temporary)
//     -> take .data() and .size() from QByteArray
//     -> fill CRustStrView {data, len}
//     -> Rust receives CRustStrView
//     -> from_utf8_unchecked() interprets as &str
//
// Important: C++ creates a temporary variable ($tmp) of type QByteArray
// that lives until the end of the function call. Rust gets &str
// that is valid only for the duration of this call.
//
// from_utf8_unchecked is safe because QString::toUtf8() guarantees
// valid UTF-8 (Qt converts from internal UTF-16 to UTF-8).
// =============================================================================
foreign_typemap!(
    ($p:r_type) QRustStrView <= CRustStrView {
        $out = unsafe {
            let slice: &[u8] = ::std::slice::from_raw_parts($p.data as *const u8, $p.len);
            ::std::str::from_utf8_unchecked(slice)
        };
    };
    ($p:f_type, $tmp:temporary, unique_prefix="/*&str*/",
     req_modules = ["<QString>"]) <= "/*&str*/const QString &" r#"
          auto $tmp = $p.toUtf8();
          $out;
          $out.data = $tmp.data();
          $out.len = $tmp.size();
"#;
);


// =============================================================================
// 6. QFsPath - &Path <- QString
// =============================================================================
// Direction: C++ -> Rust (function argument)
//
// Chain:
//   C++ const QString & -> QDir::toNativeSeparators() -> .toUtf8()
//     -> CRustStrView {data, len}
//     -> Rust: from_utf8_unchecked() -> Path::new()
//
// QDir::toNativeSeparators() converts "/" to "\" on Windows.
// On Linux and macOS this is a no-op (separator is already "/").
//
// Used when a Rust function takes &Path (file path).
// =============================================================================
foreign_typemap!(
    ($p:r_type) QFsPath <= CRustStrView {
        $out = unsafe {
            let slice: &[u8] = ::std::slice::from_raw_parts($p.data as *const u8, $p.len);
            ::std::path::Path::new(::std::str::from_utf8_unchecked(slice))
        };
    };
    ($p:f_type, $tmp:temporary, $native_path:temporary,
     unique_prefix="/*&Path*/",
     req_modules = ["<QString>", "<QDir>"]) <= "/*&Path*/const QString &" r#"
          auto $native_path = QDir::toNativeSeparators($p);
          auto $tmp = $native_path.toUtf8();
          $out;
          $out.data = $tmp.data();
          $out.len = $tmp.size();
"#;
);

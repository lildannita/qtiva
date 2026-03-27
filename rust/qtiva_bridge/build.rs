use flapigen::{CppConfig, LanguageConfig};
use std::{env, fs, path::Path};

static CPP_NAMESPACE: &str = "qtiva::core";
static CRATE_NAME: &str = "qtiva_flapigen";
static FLAPIGEN_CPP_INCLUDE_DIR: &str = "FLAPIGEN_CPP_INCLUDE_DIR";

fn main() {
    env_logger::init();

    let out_dir = env::var("OUT_DIR").expect("OUT_DIR not set");
    let generated_include_dir =
        env::var(FLAPIGEN_CPP_INCLUDE_DIR).expect("FLAPIGEN_CPP_INCLUDE_DIR not set");
    // For cargo: if this env variable's value changes - re-run build.rs
    println!("cargo:rerun-if-env-changed={}", FLAPIGEN_CPP_INCLUDE_DIR);
    // Headers go into a "cpp/" subdirectory so that in C++ we write:
    // #include "cpp/{...}.hpp"
    let generated_include_dir = Path::new(&generated_include_dir).join("cpp");

    let srcs = [
        Path::new("src").join("enums.rs.in"),
        Path::new("src").join("error.rs.in"),
        Path::new("src").join("cpp_glue.rs.in"),
    ];
    // Auxiliary source files that also trigger rebuild
    let aux_srcs = [
        Path::new("src").join("swig_type_map.rs"),
        Path::new("src").join("cpp_glue.rs"),
    ];

    // flapigen will receive this string via merge_type_map() and apply these rules during code generation
    let swig_type_map_code = include_str!("src/swig_type_map.rs");

    // Run flapigen.
    flapigen_expand(
        CPP_NAMESPACE,
        swig_type_map_code,
        &srcs,
        &generated_include_dir,
        &Path::new(&out_dir).join("cpp_glue.rs"),
    );

    // Track changes in src files
    for src in srcs.iter().chain(aux_srcs.iter()) {
        println!("cargo:rerun-if-changed={}", src.display());
    }

    // Track changes in already generated headers
    rebuild_if_header_files_changed(&generated_include_dir);
}

fn flapigen_expand<P: AsRef<Path>>(
    cpp_namespace: &'static str,
    swig_type_map: &str,
    from_srcs: &[P],
    generated_include_dir: &Path,
    out: &Path,
) {
    fs::create_dir_all(generated_include_dir).unwrap();

    let cpp_cfg = CppConfig::new(generated_include_dir.into(), cpp_namespace.into());

    let swig_gen = flapigen::Generator::new(LanguageConfig::CppConfig(cpp_cfg))
        .rustfmt_bindings(true)
        // Callback "EnumClass": called when flapigen encounters
        // #[derive(EnumClass)] in a .rs.in file.
        // By default flapigen generates C-style `enum Foo { ... }`.
        // Our callback turns it into C++11 `enum class Foo { ... }`,
        // providing a scoped enum (safer, no name leaking).
        .register_enum_attribute_callback("EnumClass", |code, enum_name| {
            enum_class(code, enum_name, cpp_namespace);
        })
        .merge_type_map("swig_type_map", swig_type_map);
    swig_gen.expand_many(CRATE_NAME, from_srcs, out);
}

fn enum_class(code: &mut Vec<u8>, enum_name: &str, cpp_namespace: &str) {
    let ns_needle = format!("namespace {cpp_namespace} {{");
    if find_bytes(code, ns_needle.as_bytes()).is_none() {
        return;
    }
    let enum_prefix = "enum ";
    let needle = format!("{enum_prefix}{enum_name}");
    if let Some(pos) = find_bytes(code, needle.as_bytes()) {
        let insert_pos = pos + enum_prefix.len();
        code.splice(insert_pos..insert_pos, b"class ".iter().copied());
    }
}

fn find_bytes(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).position(|w| w == needle)
}

fn rebuild_if_header_files_changed(include_dir: &Path) {
    let Ok(entries) = fs::read_dir(include_dir) else {
        return;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        let is_header = path
            .extension()
            .is_some_and(|ext| ext == "h" || ext == "hpp");
        if path.is_file() && is_header {
            println!("cargo:rerun-if-changed={}", path.display());
        }
    }
}

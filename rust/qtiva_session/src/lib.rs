mod apps;
mod args;
mod error;
mod session;

pub use apps::{AppCatalog, AppProfileEntry};
pub use error::SessionError;
pub use session::{LaunchInfo, LaunchKind, Session};

use jiff::fmt::friendly::SpanParser;
use serde::{de::Error as _, Deserialize, Deserializer};
use std::time::Duration;

use crate::ConfigError;

/// Parse a duration string like "5000ms", "5s", "2m", "1m30s" into `std::time::Duration`.
fn parse_duration(input: &str) -> Result<Duration, ConfigError> {
    const MAX: Duration = Duration::from_secs(60 * 60);

    let s = input.trim();
    if s.is_empty() {
        return Err(ConfigError::InvalidDuration {
            value: s.into(),
            reason: "empty value",
        });
    }

    let d =
        SpanParser::new()
            .parse_unsigned_duration(s)
            .map_err(|_| ConfigError::InvalidDuration {
                value: s.into(),
                reason: "invalid friendly duration",
            })?;

    if d > MAX {
        return Err(ConfigError::InvalidDuration {
            value: s.into(),
            reason: "duration must be <= 1h",
        });
    }

    Ok(d)
}

fn parse_timeout(input: &str) -> Result<Duration, ConfigError> {
    let timeout = parse_duration(input)?;
    if timeout < Duration::from_millis(1) {
        return Err(ConfigError::InvalidDuration {
            value: input.trim().into(),
            reason: "timeout must be >= 1ms",
        });
    }

    Ok(timeout)
}

pub(crate) fn deserialize_duration<'de, D>(de: D) -> Result<Duration, D::Error>
where
    D: Deserializer<'de>,
{
    let s = String::deserialize(de)?;
    parse_duration(&s).map_err(D::Error::custom)
}

pub(crate) fn deserialize_duration_opt<'de, D>(de: D) -> Result<Option<Duration>, D::Error>
where
    D: Deserializer<'de>,
{
    let opt = Option::<String>::deserialize(de)?;
    opt.map(|s| parse_duration(&s).map_err(D::Error::custom))
        .transpose()
}

pub(crate) fn deserialize_timeout<'de, D>(de: D) -> Result<Duration, D::Error>
where
    D: Deserializer<'de>,
{
    let s = String::deserialize(de)?;
    parse_timeout(&s).map_err(D::Error::custom)
}

pub(crate) fn deserialize_timeout_opt<'de, D>(de: D) -> Result<Option<Duration>, D::Error>
where
    D: Deserializer<'de>,
{
    let opt = Option::<String>::deserialize(de)?;
    opt.map(|s| parse_timeout(&s).map_err(D::Error::custom))
        .transpose()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ok_duration() {
        assert_eq!(
            parse_duration("5000ms").unwrap(),
            Duration::from_millis(5000)
        );
        assert_eq!(parse_duration("5s").unwrap(), Duration::from_secs(5));
        assert_eq!(parse_duration("5sec").unwrap(), Duration::from_secs(5));
        assert_eq!(parse_duration("2m").unwrap(), Duration::from_mins(2));

        assert_eq!(
            parse_duration("1m30s").unwrap(),
            Duration::from_millis(90_000)
        );
        assert_eq!(
            parse_duration("1m30s500ms").unwrap(),
            Duration::from_millis(90_500)
        );
        assert_eq!(
            parse_duration("1m 30s").unwrap(),
            Duration::from_millis(90_000)
        );
        assert_eq!(
            parse_duration("1m 30s 500ms").unwrap(),
            Duration::from_millis(90_500)
        );
        assert_eq!(
            parse_duration("1m 30s500ms").unwrap(),
            Duration::from_millis(90_500)
        );
        assert_eq!(
            parse_duration("1m30s 500ms").unwrap(),
            Duration::from_millis(90_500)
        );

        assert_eq!(parse_duration("0ms").unwrap(), Duration::ZERO);
        assert_eq!(parse_duration("0s").unwrap(), Duration::ZERO);
        assert_eq!(parse_duration("0m").unwrap(), Duration::ZERO);

        assert_eq!(parse_duration("  5s  ").unwrap(), Duration::from_secs(5));
        assert_eq!(
            parse_duration("999999ms").unwrap(),
            Duration::from_millis(999_999)
        );
    }

    #[test]
    fn err_duration() {
        fn assert_invalid(input: &str, expected_value: &str, expected_reason: &str) {
            let err = parse_duration(input).unwrap_err();
            match err {
                ConfigError::InvalidDuration { value, reason } => {
                    assert_eq!(value, expected_value);
                    assert_eq!(reason, expected_reason);
                }
                other => panic!("unexpected error variant: {other:?}"),
            }
        }

        // empty
        assert_invalid("", "", "empty value");
        assert_invalid("   ", "", "empty value");

        // invalid friendly duration
        assert_invalid("5", "5", "invalid friendly duration");
        assert_invalid("ms", "ms", "invalid friendly duration");
        assert_invalid("-5s", "-5s", "invalid friendly duration");
        assert_invalid("1m-2s", "1m-2s", "invalid friendly duration");
        assert_invalid("1m30", "1m30", "invalid friendly duration");
        assert_invalid("1m 30x", "1m 30x", "invalid friendly duration");

        // > 1 hour
        assert_invalid("1h1ms", "1h1ms", "duration must be <= 1h");
        assert_invalid("60m1s", "60m1s", "duration must be <= 1h");
        assert_invalid("   60m1s   ", "60m1s", "duration must be <= 1h");
        assert_invalid("3600001ms", "3600001ms", "duration must be <= 1h");
    }
}

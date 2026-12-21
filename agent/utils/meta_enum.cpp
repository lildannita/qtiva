#include "meta_enum.hpp"

#include <QByteArray>
#include <QMetaObject>
#include <QMetaType>
#include <QObject>
#include <QVariant>

#include <cstring>

namespace {
template <typename T> T storedAs(const void *data)
{
    T result;
    std::memcpy(&result, data, sizeof(T));
    return result;
}

template <typename Signed, typename Unsigned>
std::optional<qint64> smallEnumValue(const QVariant &value,
                                     const std::optional<QMetaEnum> &metaEnum, QString &error)
{
    const qint64 asSigned = storedAs<Signed>(value.constData());
    const qint64 asUnsigned = storedAs<Unsigned>(value.constData());
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    Q_UNUSED(metaEnum);
    Q_UNUSED(error);
    const QMetaType metaType(value.userType());
    return metaType.flags().testFlag(QMetaType::IsUnsignedEnumeration) ? asUnsigned : asSigned;
#else
    // A one- or two-byte enum. Qt 5 does not tell its sign: the reading with a
    // key of the enum wins, and with a key for both or neither there is no answer.
    if (asSigned == asUnsigned) {
        return asSigned;
    }
    const auto hasKey = [&metaEnum](qint64 number) {
        return metaEnum.has_value() && metaEnum->valueToKey(static_cast<int>(number)) != nullptr;
    };
    const bool signedKey = hasKey(asSigned);
    if (signedKey != hasKey(asUnsigned)) {
        return signedKey ? asSigned : asUnsigned;
    }
    error = QStringLiteral("Qt 5 cannot tell whether enum %1 value is %2 or %3")
                .arg(QString::fromLatin1(value.typeName()), QString::number(asSigned),
                     QString::number(asUnsigned));
    return std::nullopt;
#endif
}

const QMetaObject *metaObjectForTypeName(const QByteArray &typeName)
{
    if (typeName.isEmpty()) {
        return nullptr;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return QMetaType::fromName(typeName).metaObject();
#else
    const int id = QMetaType::type(typeName.constData());
    if (id == QMetaType::UnknownType) {
        return nullptr;
    }
    return QMetaType::metaObjectForType(id);
#endif
}
} // namespace

namespace qtiva::agent::utils {
bool isVariantEnum(const QVariant &value)
{
    if (!value.isValid()) {
        return false;
    }
    const QMetaType mt(value.userType());
    if (!mt.isValid()) {
        return false;
    }
    const auto flags = mt.flags();
    if (flags & QMetaType::IsEnumeration) {
        return true;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (flags & QMetaType::IsUnsignedEnumeration) {
        return true;
    }
#endif
    return false;
}

std::optional<QMetaEnum> findMetaEnum(const QVariant &value, const char *canonicalTypeName)
{
    QByteArray typeName(canonicalTypeName ? canonicalTypeName : value.typeName());
    if (typeName.isEmpty()) {
        return std::nullopt;
    }

    QByteArray enumName = typeName;
    const auto sep = enumName.lastIndexOf("::");
    if (sep >= 0) {
        enumName = enumName.mid(sep + 2);
    }

    if (const auto *mo = metaObjectForTypeName(typeName)) {
        const auto idx = mo->indexOfEnumerator(enumName.constData());
        if (idx >= 0) {
            return mo->enumerator(idx);
        }
    }

    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QMetaObject *mo = &Qt::staticMetaObject;
#else
        struct QtMetaObjectAccessor : public QObject {
            using QObject::staticQtMetaObject;
        };
        const auto *mo = &QtMetaObjectAccessor::staticQtMetaObject;
#endif
        const auto idx = mo->indexOfEnumerator(enumName.constData());
        if (idx >= 0) {
            return mo->enumerator(idx);
        }
    }

    return std::nullopt;
}

std::optional<qint64> enumValue(const QVariant &value, const std::optional<QMetaEnum> &metaEnum,
                                QString &error)
{
    // QFlags<T> is not convertible to int in Qt 5, so the stored integer is
    // copied out by its size
    const auto *data = value.constData();
    if (data == nullptr) {
        return value.toLongLong();
    }
    switch (QMetaType(value.userType()).sizeOf()) {
    case 1:
        return smallEnumValue<qint8, quint8>(value, metaEnum, error);
    case 2:
        return smallEnumValue<qint16, quint16>(value, metaEnum, error);
    case 4:
        // A mask is no negative number. An enum is an int, as QMetaEnum gives
        // its keys: an unsigned one above INT_MAX is negative here, but the
        // same in Qt 5, which does not tell its sign, and in Qt 6.
        if (metaEnum.has_value() && metaEnum->isFlag()) {
            return storedAs<quint32>(data);
        }
        return storedAs<qint32>(data);
    case 8:
        // Moc keeps the keys in 32 bits: keys beyond them would match wrong values
        error = QStringLiteral("64-bit enum %1 is not supported")
                    .arg(QString::fromLatin1(value.typeName()));
        return std::nullopt;
    default:
        break;
    }
    return value.toLongLong();
}
} // namespace qtiva::agent::utils

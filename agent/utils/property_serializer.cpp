#include "property_serializer.hpp"

#include <QObject>
#include <QMetaObject>
#include <QMetaProperty>
#include <QMetaEnum>
#include <QMetaType>
#include <QVariant>

#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QBitArray>
#include <QChar>
#include <QDate>
#include <QTime>
#include <QDateTime>
#include <QTimeZone>
#include <QUrl>
#include <QUuid>
#include <QLocale>
#include <QRegularExpression>

#include <QPoint>
#include <QSize>
#include <QRect>
#include <QLine>
#include <QMargins>
#include <QPolygon>

#include <QColor>
#include <QBrush>
#include <QPen>
#include <QFont>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QBitmap>
#include <QPalette>
#include <QCursor>
#include <QTransform>
#include <QMatrix4x4>
#include <QRegion>

#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QQuaternion>

#include <QEasingCurve>
#include <QAbstractItemModel> // for QModelIndex and QPersistentModelIndex

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QMatrix>
#include <QRegExp>
#endif

#include <QJsonValue>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>

#include <QSequentialIterable>
#include <QAssociativeIterable>

#include <QGuiApplication>
#include <QWidget>
#include <QLoggingCategory>

#include <optional>

// Required for qMetaTypeId<const QMetaObject*>() and <const QMatrix4x4*>() /
// <const QObject*>() are pointer types that we check against qMetaTypeId.
// Q_DECLARE_METATYPE must be at the trans-unit level, outside of namespaces.
Q_DECLARE_METATYPE(const QMetaObject *)
Q_DECLARE_METATYPE(const QMatrix4x4 *)
Q_DECLARE_METATYPE(const QObject *)

// In Qt 5, QMargins/QMarginsF/QTimeZone do NOT have a built-in qMetaTypeId -
// value<T>() will not compile without Q_DECLARE_METATYPE. In Qt 6, they are built-in,
// the macro is harmless there (re-specialization with the same contents).
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
Q_DECLARE_METATYPE(QMargins)
Q_DECLARE_METATYPE(QMarginsF)
Q_DECLARE_METATYPE(QTimeZone)
#endif

namespace {
static const int kHexPreviewLength = 16;
static const int kPrintablePreviewLength = 64;

static const char kMarkerNotReadable[] = "<not readable>";
static const char kMarkerInvalid[] = "<invalid>";
static const char kMarkerEmpty[] = "<empty>";
static const char kMarkerNull[] = "<null>";
static const char kMarkerUnknown[] = "<unknown>";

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

QString objectToString(const QObject *obj)
{
    if (obj == nullptr) {
        return QStringLiteral("QObject(0x0)");
    }

    const auto address = QStringLiteral("0x%1").arg(reinterpret_cast<quintptr>(obj),
                                                    QT_POINTER_SIZE * 2, 16, QLatin1Char('0'));
    const auto className = QString::fromUtf8(obj->metaObject()->className());
    const auto objectName = obj->objectName();

    if (!objectName.isEmpty()) {
        return QStringLiteral("%1(%2, \"%3\")").arg(className, address, objectName);
    }

    // If object name is empty, trying to get window title (if it is QWidget)
    if (const auto *widget = qobject_cast<const QWidget *>(obj)) {
        const auto title = widget->windowTitle();
        if (!title.isEmpty()) {
            return QStringLiteral("%1(%2, title=\"%3\")").arg(className, address, title);
        }
    }

    return QStringLiteral("%1(%2)").arg(className, address);
}

QString matrix4x4ToString(const QMatrix4x4 &matrix)
{
    QStringList rows;
    rows.reserve(4);
    for (int i = 0; i < 4; i++) {
        QStringList cols;
        cols.reserve(4);
        for (int j = 0; j < 4; j++) {
            cols.push_back(QString::number(matrix(i, j)));
        }
        rows.push_back(cols.join(QLatin1Char(' ')));
    }
    return QLatin1Char('[') + rows.join(QStringLiteral(", ")) + QLatin1Char(']');
}

QString matrix4x4ToString(const QMatrix4x4 *matrix)
{
    if (matrix == nullptr) {
        return QString::fromLatin1(kMarkerNull);
    }
    return matrix4x4ToString(*matrix);
}

template <typename V> QString vectorToString(const V &vector, int dimension)
{
    QStringList parts;
    parts.reserve(dimension);
    for (int i = 0; i < dimension; ++i) {
        parts.push_back(QString::number(vector[i]));
    }
    return QLatin1Char('[') + parts.join(QStringLiteral(", ")) + QLatin1Char(']');
}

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

std::optional<QMetaEnum> findMetaEnum(const QVariant &value,
                                      const char *canonicalTypeName = nullptr)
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

QString formatEnum(const QMetaEnum &me, const QVariant &value)
{
    int intValue = 0;
    if (me.isFlag() && QMetaType(value.userType()).sizeOf() == sizeof(int)) {
        if (value.constData() != nullptr) {
            intValue = *static_cast<const int *>(value.constData());
        }
    }
    else {
        intValue = value.toInt();
    }

    if (me.isFlag()) {
        const auto keys = me.valueToKeys(intValue);
        return keys.isEmpty() ? QString::number(intValue) : QString::fromUtf8(keys);
    }
    const auto *key = me.valueToKey(intValue);
    return key != nullptr ? QString::fromUtf8(key) : QString::number(intValue);
}

QString variantToString(const QVariant &value)
{
    if (!value.isValid()) {
        return QString::fromLatin1(kMarkerInvalid);
    }

    // -----------------------------------------------------------------
    // 1. switch on built-in Qt types
    // -----------------------------------------------------------------
    switch (value.userType()) {
    // ---- Basic ----
    case QMetaType::Bool:
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QMetaType::UChar: {
        const auto c = value.value<uchar>();
        return QString::number(c) + QLatin1String(" '") + QChar(c) + QLatin1Char('\'');
    }
    case QMetaType::QChar: {
        const auto ch = value.value<QChar>();
        return QStringLiteral("'%1' (U+%2)")
            .arg(ch)
            .arg(QString::number(ch.unicode(), 16).toUpper().rightJustified(4, QLatin1Char('0')));
    }
    // ---- Strings / Bytes ----
    case QMetaType::QString: {
        const auto s = value.toString();
        return s.isEmpty() ? QString::fromLatin1(kMarkerEmpty) : s;
    }
    case QMetaType::QByteArray: {
        const auto ba = value.toByteArray();
        if (ba.isEmpty()) {
            return QString::fromLatin1(kMarkerEmpty);
        }
        // Printable (UTF-8)? - show as text; if long - with tail
        const auto asText = QString::fromUtf8(ba);
        bool printable = true;
        for (QChar ch : asText) {
            if (!ch.isPrint() && ch != QLatin1Char('\n') && ch != QLatin1Char('\t')) {
                printable = false;
                break;
            }
        }
        if (printable) {
            if (ba.size() <= kPrintablePreviewLength) {
                return QStringLiteral("\"%1\"").arg(asText);
            }
            return QStringLiteral("\"%1...\" (%2 bytes)")
                .arg(asText.left(kPrintablePreviewLength))
                .arg(ba.size());
        }
        // Binary - hex preview first N bytes
        QStringList hex;
        const auto take = qMin(ba.size(), kHexPreviewLength);
        hex.reserve(take);
        for (int i = 0; i < take; ++i) {
            hex.push_back(
                QStringLiteral("0x%1").arg(static_cast<quint8>(ba.at(i)), 2, 16, QLatin1Char('0')));
        }
        return QStringLiteral("%1%2 (%3 bytes)")
            .arg(hex.join(QLatin1Char(' ')), ba.size() > 16 ? QStringLiteral(" ...") : QString(),
                 QString::number(ba.size()));
    }
    case QMetaType::QBitArray: {
        const auto bits = value.toBitArray();
        if (bits.isEmpty()) {
            return QString::fromLatin1(kMarkerEmpty);
        }
        QString s;
        s.reserve(bits.size());
        for (int i = 0; i < bits.size(); ++i) {
            s.append(bits.testBit(i) ? QLatin1Char('1') : QLatin1Char('0'));
        }
        return QStringLiteral("[%1] (%2 bits)").arg(s).arg(bits.size());
    }
    case QMetaType::QStringList: {
        const auto sz = value.toStringList().size();
        if (sz == 0) {
            return QString::fromLatin1(kMarkerEmpty);
        }
        if (sz == 1) {
            return value.toStringList().at(0);
        }
        return QStringLiteral("<%1 entries>").arg(sz);
    }
    // ---- Date / time / locale / URL / UUID ----
    case QMetaType::QDate:
        return value.toDate().toString(Qt::ISODate);
    case QMetaType::QTime:
        return value.toTime().toString(Qt::ISODateWithMs);
    case QMetaType::QDateTime:
        return value.toDateTime().toString(Qt::ISODateWithMs);
    case QMetaType::QLocale:
        return value.toLocale().name();
    case QMetaType::QUrl: {
        const auto s = value.toUrl().toString(QUrl::PrettyDecoded);
        return s.isEmpty() ? QString::fromLatin1(kMarkerEmpty) : s;
    }
    case QMetaType::QUuid:
        return value.toUuid().toString(QUuid::WithoutBraces);
    case QMetaType::QRegularExpression: {
        const auto re = value.toRegularExpression();
        const auto pat = re.pattern();
        return pat.isEmpty() ? QString::fromLatin1(kMarkerEmpty) : QStringLiteral("/%1/").arg(pat);
    }
    // ---- Geometry ----
    case QMetaType::QPoint: {
        const auto p = value.toPoint();
        return QStringLiteral("%1, %2").arg(p.x()).arg(p.y());
    }
    case QMetaType::QPointF: {
        const auto p = value.toPointF();
        return QStringLiteral("%1, %2").arg(p.x()).arg(p.y());
    }
    case QMetaType::QSize: {
        const auto s = value.toSize();
        return QStringLiteral("%1 x %2").arg(s.width()).arg(s.height());
    }
    case QMetaType::QSizeF: {
        const auto s = value.toSizeF();
        return QStringLiteral("%1 x %2").arg(s.width()).arg(s.height());
    }
    case QMetaType::QRect: {
        const auto r = value.toRect();
        return QStringLiteral("%1, %2 %3 x %4")
            .arg(r.x())
            .arg(r.y())
            .arg(r.width())
            .arg(r.height());
    }
    case QMetaType::QRectF: {
        const auto r = value.toRectF();
        return QStringLiteral("%1, %2 %3 x %4")
            .arg(r.x())
            .arg(r.y())
            .arg(r.width())
            .arg(r.height());
    }
    case QMetaType::QLine: {
        const auto l = value.toLine();
        return QStringLiteral("%1, %2 → %3, %4").arg(l.x1()).arg(l.y1()).arg(l.x2()).arg(l.y2());
    }
    case QMetaType::QLineF: {
        const auto l = value.toLineF();
        return QStringLiteral("%1, %2 → %3, %4").arg(l.x1()).arg(l.y1()).arg(l.x2()).arg(l.y2());
    }
    // ---- Graphics ----
    case QMetaType::QColor: {
        const auto c = value.value<QColor>();
        if (!c.isValid()) {
            return QString::fromLatin1(kMarkerInvalid);
        }
        return QStringLiteral("%1 (rgba %2,%3,%4,%5)")
            .arg(c.name(QColor::HexArgb))
            .arg(c.red())
            .arg(c.green())
            .arg(c.blue())
            .arg(c.alpha());
    }
    case QMetaType::QBrush: {
        const auto b = value.value<QBrush>();
        const auto me = findMetaEnum(QVariant::fromValue<int>(b.style()), "Qt::BrushStyle");
        const auto style = me ? formatEnum(*me, QVariant::fromValue<int>(b.style()))
                              : QString::number(int(b.style()));
        return QStringLiteral("%1, %2").arg(style, b.color().name(QColor::HexArgb));
    }
    case QMetaType::QPen: {
        const auto p = value.value<QPen>();
        const auto me = findMetaEnum(QVariant::fromValue<int>(p.style()), "Qt::PenStyle");
        const auto style = me ? formatEnum(*me, QVariant::fromValue<int>(p.style()))
                              : QString::number(int(p.style()));
        return QStringLiteral("%1, width=%2, %3")
            .arg(style, QString::number(p.widthF()), p.color().name(QColor::HexArgb));
    }
    case QMetaType::QFont: {
        const auto f = value.value<QFont>();
        QStringList flags;
        if (f.bold()) {
            flags << QStringLiteral("bold");
        }
        if (f.italic()) {
            flags << QStringLiteral("italic");
        }
        if (f.underline()) {
            flags << QStringLiteral("underline");
        }
        if (f.strikeOut()) {
            flags << QStringLiteral("strikeout");
        }
        auto base = QStringLiteral("%1, %2pt").arg(f.family()).arg(f.pointSizeF());
        if (!flags.isEmpty()) {
            base += QStringLiteral(" [") + flags.join(QLatin1Char(',')) + QLatin1Char(']');
        }
        return base;
    }
    case QMetaType::QIcon: {
        const auto icon = value.value<QIcon>();
        if (icon.isNull()) {
            return QStringLiteral("<no icon>");
        }
        const auto sizes = icon.availableSizes();
        if (sizes.isEmpty()) {
            return QStringLiteral("<icon>");
        }
        QStringList parts;
        parts.reserve(sizes.size());
        for (const auto &s : sizes) {
            parts.push_back(QStringLiteral("%1 x %2").arg(s.width()).arg(s.height()));
        }
        return parts.join(QStringLiteral(", "));
    }
    case QMetaType::QImage: {
        const auto img = value.value<QImage>();
        if (img.isNull()) {
            return QString::fromLatin1(kMarkerNull);
        }
        return QStringLiteral("%1 x %2, format=%3")
            .arg(img.width())
            .arg(img.height())
            .arg(int(img.format()));
    }
    case QMetaType::QPixmap: {
        const auto px = value.value<QPixmap>();
        if (px.isNull()) {
            return QString::fromLatin1(kMarkerNull);
        }
        return QStringLiteral("%1 x %2, depth=%3").arg(px.width()).arg(px.height()).arg(px.depth());
    }
    case QMetaType::QBitmap: {
        const auto bm = value.value<QBitmap>();
        if (bm.isNull()) {
            return QString::fromLatin1(kMarkerNull);
        }
        return QStringLiteral("%1 x %2").arg(bm.width()).arg(bm.height());
    }
    case QMetaType::QPalette: {
        const auto pal = value.value<QPalette>();
        if (qApp != nullptr && pal == qApp->palette()) {
            return QStringLiteral("<inherited>");
        }
        return QStringLiteral("<custom>");
    }
#ifndef QT_NO_CURSOR
    case QMetaType::QCursor: {
        const auto cur = value.value<QCursor>();
        const auto me = findMetaEnum(QVariant::fromValue<int>(cur.shape()), "Qt::CursorShape");
        if (me) {
            return formatEnum(*me, QVariant::fromValue<int>(cur.shape()));
        }
        return QString::number(int(cur.shape()));
    }
#endif
    case QMetaType::QTransform: {
        const auto t = value.value<QTransform>();
        return QStringLiteral("[%1 %2 %3, %4 %5 %6, %7 %8 %9]")
            .arg(t.m11())
            .arg(t.m12())
            .arg(t.m13())
            .arg(t.m21())
            .arg(t.m22())
            .arg(t.m23())
            .arg(t.m31())
            .arg(t.m32())
            .arg(t.m33());
    }
    case QMetaType::QRegion: {
        const auto reg = value.value<QRegion>();
        if (reg.isEmpty()) {
            return QString::fromLatin1(kMarkerEmpty);
        }
        const auto bb = reg.boundingRect();
        return QStringLiteral("%1 rects, bbox=%2 x %3")
            .arg(reg.rectCount())
            .arg(bb.width())
            .arg(bb.height());
    }
    case QMetaType::QPolygon: {
        const auto pg = value.value<QPolygon>();
        return pg.isEmpty() ? QString::fromLatin1(kMarkerEmpty)
                            : QStringLiteral("<%1 points>").arg(pg.size());
    }
    case QMetaType::QPolygonF: {
        const auto pg = value.value<QPolygonF>();
        return pg.isEmpty() ? QString::fromLatin1(kMarkerEmpty)
                            : QStringLiteral("<%1 points>").arg(pg.size());
    }
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    case QMetaType::QMatrix: {
        const auto m = value.value<QMatrix>();
        return QStringLiteral("[%1 %2, %3 %4, %5 %6]")
            .arg(m.m11())
            .arg(m.m12())
            .arg(m.m21())
            .arg(m.m22())
            .arg(m.dx())
            .arg(m.dy());
    }
    case QMetaType::QRegExp: {
        const auto re = value.toRegExp();
        return QStringLiteral("/%1/").arg(re.pattern());
    }
#endif
    default:
        break;
    }

    // -----------------------------------------------------------------
    // 2. Types with dynamic ids
    // -----------------------------------------------------------------
    if (value.userType() == qMetaTypeId<const QMetaObject *>()) {
        const auto *mo = value.value<const QMetaObject *>();
        return mo == nullptr ? QString::fromLatin1(kMarkerNull)
                             : QString::fromUtf8(mo->className());
    }
    if (value.userType() == qMetaTypeId<QMatrix4x4>()) {
        return matrix4x4ToString(value.value<QMatrix4x4>());
    }
    if (value.userType() == qMetaTypeId<const QMatrix4x4 *>()) {
        return matrix4x4ToString(value.value<const QMatrix4x4 *>());
    }
    if (value.userType() == qMetaTypeId<QVector2D>()) {
        return vectorToString(value.value<QVector2D>(), 2);
    }
    if (value.userType() == qMetaTypeId<QVector3D>()) {
        return vectorToString(value.value<QVector3D>(), 3);
    }
    if (value.userType() == qMetaTypeId<QVector4D>()) {
        return vectorToString(value.value<QVector4D>(), 4);
    }
    if (value.userType() == qMetaTypeId<QQuaternion>()) {
        const auto q = value.value<QQuaternion>();
        return QStringLiteral("[%1; %2, %3, %4]").arg(q.scalar()).arg(q.x()).arg(q.y()).arg(q.z());
    }
    if (value.userType() == qMetaTypeId<QMargins>()) {
        const auto m = value.value<QMargins>();
        return QStringLiteral("%1, %2, %3, %4")
            .arg(m.left())
            .arg(m.top())
            .arg(m.right())
            .arg(m.bottom());
    }
    if (value.userType() == qMetaTypeId<QMarginsF>()) {
        const auto m = value.value<QMarginsF>();
        return QStringLiteral("%1, %2, %3, %4")
            .arg(m.left())
            .arg(m.top())
            .arg(m.right())
            .arg(m.bottom());
    }
    if (value.userType() == qMetaTypeId<QTimeZone>()) {
        return QString::fromUtf8(value.value<QTimeZone>().id());
    }
    if (value.userType() == qMetaTypeId<QEasingCurve>()) {
        const auto ec = value.toEasingCurve();
        const auto me = findMetaEnum(QVariant::fromValue<QEasingCurve::Type>(ec.type()),
                                     "QEasingCurve::Type");
        if (me) {
            return formatEnum(*me, QVariant::fromValue<int>(int(ec.type())));
        }
        return QString::number(int(ec.type()));
    }
    if (value.userType() == qMetaTypeId<QSet<QByteArray>>()) {
        const auto set = value.value<QSet<QByteArray>>();
        if (set.isEmpty()) {
            return QString::fromLatin1(kMarkerEmpty);
        }
        return QStringLiteral("<%1 entries>").arg(set.size());
    }
    if (value.userType() == qMetaTypeId<QModelIndex>()
        || value.userType() == qMetaTypeId<QPersistentModelIndex>()) {
        // value.value<QModelIndex>() works in Qt 5 and Qt 6
        // value.toModelIndex() is new in Qt 6
        const auto idx = value.userType() == qMetaTypeId<QModelIndex>()
                             ? value.value<QModelIndex>()
                             : QModelIndex(value.value<QPersistentModelIndex>());
        if (!idx.isValid()) {
            return QString::fromLatin1(kMarkerInvalid);
        }
        return QStringLiteral("row=%1, col=%2, model=%3")
            .arg(idx.row())
            .arg(idx.column())
            .arg(objectToString(idx.model()));
    }
    // JSON: size only for containers
    if (value.userType() == qMetaTypeId<QJsonObject>()) {
        const auto sz = value.value<QJsonObject>().size();
        return sz == 0 ? QString::fromLatin1(kMarkerEmpty) : QStringLiteral("<%1 entries>").arg(sz);
    }
    if (value.userType() == qMetaTypeId<QJsonArray>()) {
        const auto sz = value.value<QJsonArray>().size();
        return sz == 0 ? QString::fromLatin1(kMarkerEmpty) : QStringLiteral("<%1 entries>").arg(sz);
    }
    if (value.userType() == qMetaTypeId<QJsonValue>()) {
        const auto v = value.value<QJsonValue>();
        if (v.isBool()) {
            return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        }
        if (v.isDouble()) {
            return QString::number(v.toDouble());
        }
        if (v.isNull()) {
            return QStringLiteral("null");
        }
        if (v.isString()) {
            const auto s = v.toString();
            return s.isEmpty() ? QString::fromLatin1(kMarkerEmpty) : s;
        }
        if (v.isArray()) {
            const auto sz = v.toArray().size();
            return sz == 0 ? QString::fromLatin1(kMarkerEmpty)
                           : QStringLiteral("<%1 entries>").arg(sz);
        }
        if (v.isObject()) {
            const auto sz = v.toObject().size();
            return sz == 0 ? QString::fromLatin1(kMarkerEmpty)
                           : QStringLiteral("<%1 entries>").arg(sz);
        }
        return QStringLiteral("undefined");
    }
    if (value.userType() == qMetaTypeId<QJsonDocument>()) {
        const auto doc = value.value<QJsonDocument>();
        if (doc.isNull()) {
            return QString::fromLatin1(kMarkerNull);
        }
        if (doc.isEmpty()) {
            return QString::fromLatin1(kMarkerEmpty);
        }
        if (doc.isObject()) {
            return QStringLiteral("<%1 entries>").arg(doc.object().size());
        }
        if (doc.isArray()) {
            return QStringLiteral("<%1 entries>").arg(doc.array().size());
        }
        return QString::fromLatin1(kMarkerUnknown);
    }

    // -----------------------------------------------------------------
    // 3. Enum via QMetaType flags (for "bare" QVariant)
    // -----------------------------------------------------------------
    if (isVariantEnum(value)) {
        const auto me = findMetaEnum(value);
        if (me) {
            return formatEnum(*me, value);
        }
        return QString::number(value.toInt());
    }

    // -----------------------------------------------------------------
    // 4. Generic-containers
    // Important: QString also canConvert<QVariantList>() in some
    // builds, so we protect it with a check for QString.
    // -----------------------------------------------------------------
    if (value.canConvert<QVariantList>() && !value.canConvert<QString>()) {
        auto it = value.value<QSequentialIterable>();
        return it.size() == 0 ? QString::fromLatin1(kMarkerEmpty)
                              : QStringLiteral("<%1 entries>").arg(it.size());
    }
    if (value.canConvert<QVariantHash>()) {
        auto it = value.value<QAssociativeIterable>();
        return it.size() == 0 ? QString::fromLatin1(kMarkerEmpty)
                              : QStringLiteral("<%1 entries>").arg(it.size());
    }

    // -----------------------------------------------------------------
    // 5. QObject* / const QObject*.
    // -----------------------------------------------------------------
    if (value.canConvert<QObject *>() || value.canConvert<const QObject *>()) {
        // First, we try const - if the QVariant stores a const QObject*,
        // value<QObject*>() may return garbage (Qt doesn't remove const when casting).
        const auto isConst = value.canConvert<const QObject *>();
        const auto *obj = isConst ? value.value<const QObject *>() : value.value<QObject *>();
        return objectToString(obj);
    }

    // -----------------------------------------------------------------
    // 6. Fallback.
    // -----------------------------------------------------------------
    const auto s = value.toString();
    if (s.isEmpty()) {
        return QString::fromLatin1(kMarkerUnknown);
    }
    return s;
}
} // namespace

namespace qtiva::agent::utils {
QString serializeProperty(const QObject *object, const QMetaProperty &metaProperty)
{
    Q_ASSERT(object != nullptr);

    if (!metaProperty.isValid() || !metaProperty.isReadable()) {
        return QString::fromLatin1(kMarkerNotReadable);
    }

    const auto value = metaProperty.read(object);
    if (metaProperty.isEnumType() || metaProperty.isFlagType()) {
        const auto me = metaProperty.enumerator();
        if (me.isValid()) {
            return formatEnum(me, value);
        }
    }

    return variantToString(value);
}

QString serializeProperty(const QVariant &value)
{
    return variantToString(value);
}

QJsonObject serializeAllProperties(const QObject *object)
{
    Q_ASSERT(object != nullptr);

    QJsonObject result;

    const QMetaObject *mo = object->metaObject();
    Q_ASSERT(mo != nullptr);

    const auto propertyCount = mo->propertyCount();

    for (int i = 0; i < propertyCount; ++i) {
        const auto p = mo->property(i);
        result.insert(QString::fromUtf8(p.name()), serializeProperty(object, p));
    }

    const auto dynamicNames = object->dynamicPropertyNames();
    for (const auto &name : dynamicNames) {
        result.insert(QString::fromUtf8(name), variantToString(object->property(name.constData())));
    }

    return result;
}
} // namespace qtiva::agent::utils
#include "viewportslayoutmodel.h"

#include <algorithm>
#include <utility>

#include <QMetaMethod>
#include <QMetaProperty>

ViewportsLayoutItem::ViewportsLayoutItem(QObject *parent)
    : QObject(parent)
{
    QMetaMethod changedMethod = QMetaMethod::fromSignal(&ViewportsLayoutItem::changed);
    for (int i = staticMetaObject.methodOffset(); i < staticMetaObject.methodCount(); ++i) {
        QMetaMethod method = staticMetaObject.method(i);
        if (method.methodType() == QMetaMethod::Signal && method != changedMethod) {
            connect(this, method, this, changedMethod);
        }
    }
}

ViewportsLayoutModel::ViewportsLayoutModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_columns(0)
    , m_rows(0)
{
    const QMetaObject* meta = &ViewportsLayoutItem::staticMetaObject;
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        QMetaProperty property = meta->property(i);
        m_roleNames[Qt::UserRole + i] = property.name();
    }

    connect(this, &ViewportsLayoutModel::dataChanged, this, &ViewportsLayoutModel::changed);
    connect(this, &ViewportsLayoutModel::sizeChanged, this, &ViewportsLayoutModel::changed);
}

int ViewportsLayoutModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_items.size();
}

QVariant ViewportsLayoutModel::data(const QModelIndex &index, int role) const
{
    if (!hasIndex(index.row(), index.column(), index.parent()) || !m_roleNames.contains(role)) {
        return {};
    }

    auto *item = get(index.row());
    return item ? item->property(m_roleNames.value(role)) : QVariant();
}

bool ViewportsLayoutModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!hasIndex(index.row(), index.column(), index.parent()) || !m_roleNames.contains(role)) {
        return false;
    }

    auto *item = get(index.row());
    if (!item) {
        return false;
    }

    if (item->setProperty(m_roleNames.value(role), value)) {
        emit dataChanged(index, index, {role});
        return true;
    }

    return false;
}

ViewportsLayoutItem *ViewportsLayoutModel::set(int index, ViewportsLayoutItem *p)
{
    if (index < 0 || index >= m_items.size()) {
        return p;
    }

    if (p == m_items.at(index)) {
        return p;
    }

    auto *old = m_items[index];
    if (old) {
        disconnect(old, &ViewportsLayoutItem::changed, this, &ViewportsLayoutModel::onItemChanged);
        if (old->parent() == this) {
            old->deleteLater();
        }
    }

    if (p) {
        if (p->parent() == nullptr) {
            p->setParent(this);
        }
        connect(p, &ViewportsLayoutItem::changed, this, &ViewportsLayoutModel::onItemChanged, Qt::UniqueConnection);
    }

    m_items[index] = p;

    const QModelIndex modelIndex = QAbstractListModel::index(index, 0);
    emit dataChanged(modelIndex, modelIndex);

    return p;
}

void ViewportsLayoutModel::onItemChanged()
{
    auto *item = qobject_cast<ViewportsLayoutItem *>(sender());
    if (!item) {
        return;
    }

    for (int i = 0; i < m_items.size(); ++i) {
        if (item == m_items.at(i)) {
            const QModelIndex modelIdx = createIndex(i, 0);
            emit dataChanged(modelIdx, modelIdx);
            break;
        }
    }
}

void ViewportsLayoutModel::resizeItems(int count)
{
    if (count > m_items.size()) {
        beginInsertRows(QModelIndex(), m_items.size(), count - 1);
        m_items.resize(count);
        endInsertRows();
    } else if (count < m_items.size()) {
        beginRemoveRows(QModelIndex(), count, m_items.size() - 1);
        for (int i = count; i < m_items.size(); ++i) {
            if (m_items[i]) {
                disconnect(m_items[i], &ViewportsLayoutItem::changed, this, &ViewportsLayoutModel::onItemChanged);
                if (m_items[i]->parent() == this) {
                    m_items[i]->deleteLater();
                }
            }
        }
        m_items.resize(count);
        endRemoveRows();
    }
}

void ViewportsLayoutModel::clear() {
    beginResetModel();
    for (auto *item : std::as_const(m_items)) {
        if (item) {
            disconnect(item, &ViewportsLayoutItem::changed, this, &ViewportsLayoutModel::onItemChanged);
            if (item->parent() == this) {
                item->deleteLater();
            }
        }
    }
    m_items.clear();
    m_columns = 0;
    m_rows = 0;
    endResetModel();
    emit sizeChanged(QSize(0, 0));
}

void ViewportsLayoutModel::resize(int columns, int rows)
{
    if (rows < 0 || columns < 0) {
        return;
    }

    columns = std::min(columns, kMaxGridDimension);
    rows = std::min(rows, kMaxGridDimension);

    const bool sizeChangedFlag = (m_columns != columns || m_rows != rows);
    const int count = rows * columns;

    m_columns = columns;
    m_rows = rows;

    resizeItems(count);
    normalize();

    if (sizeChangedFlag) {
        emit sizeChanged(QSize(m_columns, m_rows));
    }
}

void ViewportsLayoutModel::normalize()
{
    m_columns = std::clamp(m_columns, 0, kMaxGridDimension);
    m_rows = std::clamp(m_rows, 0, kMaxGridDimension);
    const int count = m_columns * m_rows;

    // Resize with proper row notifications if normalize() was called directly
    if (m_items.size() != count) {
        resizeItems(count);
    }

    int maxIterations = 5;
    while (maxIterations-- > 0) {
        bool collisionFound = false;

        // Normalize properties
        for (int index = 0; index < m_items.size(); ++index) {
            auto *item = get(index);

            if (item == nullptr) {
                QQmlEngine *engine = qmlEngine(this);

                if (engine != nullptr) {
                    item = new ViewportsLayoutItem(this);
                    QQmlEngine::setContextForObject(item, engine->rootContext());
                    set(index, item);
                }
            } else {
                int span = 1;
                int columnSpan = std::clamp(item->property("columnSpan").toInt(), 1, std::max(1, m_columns - column(index)));
                int rowSpan = std::clamp(item->property("rowSpan").toInt(), 1, std::max(1, m_rows - row(index)));

                if (columnSpan != m_columns || rowSpan != m_rows) {
                    span = std::min(rowSpan, columnSpan);
                }

                item->setProperty("columnSpan", span);
                item->setProperty("rowSpan", span);
                item->setProperty("visible", static_cast<int>(ViewportsLayoutItem::Visible::Visible));
                item->setProperty("volume", std::clamp(item->property("volume").toDouble(), 0.0, 1.0));
            }
        }

        for (int index = 0; index < m_items.size(); ++index) {
            auto item = get(index);
            if (!item) continue;

            if (item->property("visible").toInt() == static_cast<int>(ViewportsLayoutItem::Visible::Visible)) {
                int columnSpan = item->property("columnSpan").toInt();
                int rowSpan = item->property("rowSpan").toInt();

                // Iterate hidden elements
                for (int r = 0; r < rowSpan; ++r) {
                    for (int c = 0; c < columnSpan; ++c) {
                        int hiddenIndex = dataIndex(column(index) + c, row(index) + r);
                        if (hiddenIndex != index && hiddenIndex >= 0 && hiddenIndex < m_items.size()) {
                            auto hiddenItem = get(hiddenIndex);
                            if (!hiddenItem) continue;

                            if (hiddenItem->property("visible").toInt() == static_cast<int>(ViewportsLayoutItem::Visible::Visible)) {
                                hiddenItem->setProperty("columnSpan", -c);
                                hiddenItem->setProperty("rowSpan", -r);
                                hiddenItem->setProperty("visible", static_cast<int>(ViewportsLayoutItem::Visible::Hidden));
                            } else {
                                // Span collision
                                item->setProperty("columnSpan", 1);
                                item->setProperty("rowSpan", 1);
                                collisionFound = true;
                                break;
                            }
                        }
                    }
                    if (collisionFound) break;
                }
            }
            if (collisionFound) break;
        }

        if (!collisionFound) {
            break;
        }
    }

    if (!m_items.isEmpty()) {
        emit dataChanged(createIndex(0, 0), createIndex(m_items.size() - 1, 0));
    }
}

void ViewportsLayoutModel::fromJSValue(const QVariantMap &model)
{
    if (model.contains("size")) {
        QVariant val = model.value("size");
        if (val.canConvert(QMetaType::QVariantMap)) {
            int width = val.toMap().value("width").toInt();
            int height = val.toMap().value("height").toInt();
            setSize(QSize(width, height));
        }
    }

    if (model.contains("aspectRatio")) {
        QVariant val = model.value("aspectRatio");
        if (val.canConvert(QMetaType::QVariantMap)) {
            int width = val.toMap().value("width").toInt();
            int height = val.toMap().value("height").toInt();
            setAspectRatio(QSize(width, height));
        }
    }

    if (model.contains("items")) {
        QVariant val = model.value("items");
        if (val.canConvert(QMetaType::QVariantList)) {
            const QVariantList items = val.toList();
            const int commonCount = std::min(m_items.size(), items.size());
            for (int i = 0; i < commonCount; ++i) {
                auto *layoutItem = m_items.at(i);
                if (!layoutItem) {
                    continue;
                }
                const QVariantMap item = items.at(i).toMap();
                QHashIterator<int, QByteArray> role(m_roleNames);
                while (role.hasNext()) {
                    role.next();
                    const char *name = role.value().constData();
                    const QString key = QString::fromLatin1(name);
                    if (item.contains(key)) {
                        layoutItem->setProperty(name, item.value(key));
                    }
                }
            }

            for (int i = commonCount; i < m_items.size(); ++i) {
                auto *layoutItem = m_items.at(i);
                if (!layoutItem) {
                    continue;
                }
                layoutItem->setName(QString());
                layoutItem->setUrl(QString());
                layoutItem->setSubUrl(QString());
                layoutItem->setRowSpan(1);
                layoutItem->setColumnSpan(1);
                layoutItem->setVisible(ViewportsLayoutItem::Visible::Visible);
                layoutItem->setVolume(0.0);
                layoutItem->setAVFormatOptions(QVariantMap());
            }
        }
    }

    normalize();
}

QVariantMap ViewportsLayoutModel::toJSValue() const
{
    QVariantMap model;
    QVariantList items;

    for (int i = 0; i < m_items.size(); ++i) {
        auto *layoutItem = get(i);
        if (!layoutItem) {
            continue;
        }
        QVariantMap item;
        QHashIterator<int, QByteArray> role(m_roleNames);
        while (role.hasNext()) {
            role.next();
            const char *name = role.value().constData();
            item.insert(QString::fromLatin1(name), layoutItem->property(name));
        }
        items.append(item);
    }

    model["size"] = size();
    model["aspectRatio"] = m_aspectRatio;
    model["items"] = items;

    return model;
}

void ViewportsLayoutModel::setSize(const QSize &size)
{
    if (size == QSize(m_columns, m_rows)) {
        return;
    }

    resize(size.width(), size.height());
}

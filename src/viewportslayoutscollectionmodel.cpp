#include "viewportslayoutscollectionmodel.h"

#include <utility>

ViewportsLayoutsCollectionModel::ViewportsLayoutsCollectionModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(this, &ViewportsLayoutsCollectionModel::countChanged, this, &ViewportsLayoutsCollectionModel::changed);
}

QVariant ViewportsLayoutsCollectionModel::data(const QModelIndex &index, int role) const
{
    if (!hasIndex(index.row(), index.column(), index.parent()) || role != LayoutModel) {
        return QVariant();
    }

    return QVariant::fromValue(get(index.row()));
}

QHash<int, QByteArray> ViewportsLayoutsCollectionModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[LayoutModel] = "layoutModel";

    return roles;
}

int ViewportsLayoutsCollectionModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_models.size();
}

ViewportsLayoutModel *ViewportsLayoutsCollectionModel::set(int index, ViewportsLayoutModel *p)
{
    if (index < 0 || index >= m_models.size() || p == nullptr) {
        return nullptr;
    }

    if (p == m_models[index]) {
        return p;
    }

    auto *old = m_models[index];
    if (old) {
        disconnect(old, &ViewportsLayoutModel::changed, this, &ViewportsLayoutsCollectionModel::changed);
        if (old->parent() == this) {
            old->deleteLater();
        }
    }
    if (p->parent() == nullptr) {
        p->setParent(this);
    }
    m_models[index] = p;
    connect(p, &ViewportsLayoutModel::changed, this, &ViewportsLayoutsCollectionModel::changed, Qt::UniqueConnection);

    const QModelIndex modelIndex = QAbstractListModel::index(index, 0);
    emit dataChanged(modelIndex, modelIndex);

    return p;
}

void ViewportsLayoutsCollectionModel::clear()
{
    if (m_models.isEmpty()) {
        return;
    }
    beginResetModel();
    for (auto *model : std::as_const(m_models)) {
        if (model) {
            disconnect(model, &ViewportsLayoutModel::changed, this, &ViewportsLayoutsCollectionModel::changed);
            if (model->parent() == this) {
                model->deleteLater();
            }
        }
    }
    m_models.clear();
    endResetModel();

    emit countChanged(m_models.size());
}

ViewportsLayoutModel *ViewportsLayoutsCollectionModel::insert(int index, ViewportsLayoutModel *p)
{
    if (index < 0 || index > m_models.size()) {
        return nullptr;
    }

    if (p == nullptr) {
        p = new ViewportsLayoutModel(this);
        if (QQmlEngine *engine = qmlEngine(this)) {
            QQmlEngine::setContextForObject(p, engine->rootContext());
        }
    } else if (p->parent() == nullptr) {
        p->setParent(this);
    }

    beginInsertRows(QModelIndex(), index, index);
    m_models.insert(index, p);
    connect(p, &ViewportsLayoutModel::changed, this, &ViewportsLayoutsCollectionModel::changed, Qt::UniqueConnection);
    endInsertRows();

    emit countChanged(m_models.size());

    return p;
}

void ViewportsLayoutsCollectionModel::remove(int index, int count)
{
    if (index < 0 || count <= 0 || index >= m_models.size() || count > m_models.size() - index) {
        return;
    }

    beginRemoveRows(QModelIndex(), index, index + count - 1);
    for (int i = index; i < index + count; ++i) {
        if (m_models[i]) {
            disconnect(m_models[i], &ViewportsLayoutModel::changed, this, &ViewportsLayoutsCollectionModel::changed);
            if (m_models[i]->parent() == this) {
                m_models[i]->deleteLater();
            }
        }
    }
    m_models.remove(index, count);
    endRemoveRows();

    emit countChanged(m_models.size());
}

void ViewportsLayoutsCollectionModel::resize(int count)
{
    if (count < 0) {
        return;
    }

    if (count > m_models.size()) {
        const int first = m_models.size();
        const int last = count - 1;
        QQmlEngine *engine = qmlEngine(this);
        beginInsertRows(QModelIndex(), first, last);
        m_models.reserve(count);
        for (int i = first; i <= last; ++i) {
            auto *p = new ViewportsLayoutModel(this);
            if (engine) {
                QQmlEngine::setContextForObject(p, engine->rootContext());
            }
            m_models.append(p);
            connect(p, &ViewportsLayoutModel::changed, this, &ViewportsLayoutsCollectionModel::changed, Qt::UniqueConnection);
        }
        endInsertRows();
        emit countChanged(m_models.size());
    } else if (count < m_models.size()) {
        remove(count, m_models.size() - count);
    }
}

void ViewportsLayoutsCollectionModel::fromJSValue(const QVariantList &models)
{
    if (models.size() != m_models.size()) {
        resize(models.size());
    }

    for (int i = 0; i < m_models.size(); ++i) {
        if (auto *layoutModel = get(i)) {
            layoutModel->fromJSValue(models.at(i).toMap());
        }
    }
}

QVariantList ViewportsLayoutsCollectionModel::toJSValue() const
{
    QVariantList collection;

    for (int i = 0; i < m_models.size(); ++i) {
        if (auto *layoutModel = get(i)) {
            collection.append(layoutModel->toJSValue());
        }
    }

    return collection;
}

QQmlListProperty<ViewportsLayoutModel> ViewportsLayoutsCollectionModel::models()
{
    return QQmlListProperty<ViewportsLayoutModel>(this, this,
                                                  &ViewportsLayoutsCollectionModel::appendModel,
                                                  &ViewportsLayoutsCollectionModel::modelsCount,
                                                  &ViewportsLayoutsCollectionModel::model,
                                                  &ViewportsLayoutsCollectionModel::clearModels);
}

void ViewportsLayoutsCollectionModel::appendModel(QQmlListProperty<ViewportsLayoutModel> *list, ViewportsLayoutModel *p)
{
    reinterpret_cast<ViewportsLayoutsCollectionModel *>(list->data)->append(p);
}

int ViewportsLayoutsCollectionModel::modelsCount(QQmlListProperty<ViewportsLayoutModel> *list)
{
    return reinterpret_cast<ViewportsLayoutsCollectionModel *>(list->data)->count();
}

ViewportsLayoutModel *ViewportsLayoutsCollectionModel::model(QQmlListProperty<ViewportsLayoutModel> *list, int index)
{
    QObject *obj = reinterpret_cast<ViewportsLayoutsCollectionModel *>(list->data)->get(index);
    return reinterpret_cast<ViewportsLayoutModel *>(obj);
}

void ViewportsLayoutsCollectionModel::clearModels(QQmlListProperty<ViewportsLayoutModel> *list)
{
    reinterpret_cast<ViewportsLayoutsCollectionModel *>(list->data)->clear();
}

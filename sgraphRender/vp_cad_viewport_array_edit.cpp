#include "vp_associative_array_geometry.h"
#include "vp_cad_document.h"
#include "vp_cad_viewport.h"
#include "vp_document_transaction.h"

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <utility>

namespace Vp
{

const VpAssociativeArrayData* VpCadViewport::selectedArrayData() const
{
    for (VpEntityId id : m_selected_entity_ids)
    {
        const auto* entity = entityById(id);
        if (entity && entity->associative_array)
        {
            return &*entity->associative_array;
        }
    }
    return nullptr;
}

std::vector<VpEntityRecord> VpCadViewport::selectedRecords() const
{
    std::vector<VpEntityRecord> sources;
    sources.reserve(m_selected_entity_ids.size());
    for (VpEntityId entity_id : m_selected_entity_ids)
    {
        if (const VpEntityRecord* source = entityById(entity_id))
        {
            sources.push_back(*source);
        }
    }
    return sources;
}

bool VpCadViewport::hasNestedAssociativeArray(const std::vector<VpEntityRecord>& sources)
{
    return std::any_of(sources.begin(), sources.end(),
                       [](const VpEntityRecord& source)
                       {
                           return source.associative_array.has_value();
                       });
}

void VpCadViewport::commitArrayEntities(const std::vector<VpEntityRecord>& sources,
                                        std::vector<VpEntityRecord> array,
                                        const QString& transaction_label)
{
    auto transaction = m_document->beginTransaction(transaction_label);
    std::vector<VpEntityId> result_ids;
    result_ids.reserve(array.size());
    for (std::size_t index = 0; index < sources.size(); ++index)
    {
        transaction->replaceEntity(sources[index].id, std::move(array[index]));
        result_ids.push_back(sources[index].id);
    }
    for (std::size_t index = sources.size(); index < array.size(); ++index)
    {
        result_ids.push_back(transaction->addEntityCopy(std::move(array[index]), true));
    }
    transaction->commit();
    m_selected_entity_ids = std::move(result_ids);
    m_selected_entity_id = m_selected_entity_ids.front();
    m_first_point.reset();
    emitSelectionState();
}

bool VpCadViewport::editSelectedRectangularArray(int column_count, int row_count,
                                                 double column_spacing, double row_spacing)
{
    const VpAssociativeArrayData* selected_data = selectedArrayData();
    if (!selected_data || selected_data->array_type != VpArrayType::Rectangular ||
        column_count < 1 || row_count < 1 || (column_count == 1 && row_count == 1) ||
        static_cast<long long>(column_count) * row_count > 10000 ||
        !std::isfinite(column_spacing) || !std::isfinite(row_spacing) ||
        (column_count > 1 && std::abs(column_spacing) <= 1.0e-9) ||
        (row_count > 1 && std::abs(row_spacing) <= 1.0e-9))
    {
        emit commandMessage(tr("ARRAYEDIT RECT 需要已选择的矩形关联阵列和有效行列/间距。"));
        return false;
    }
    VpAssociativeArrayData parameters = *selected_data;
    parameters.column_count = column_count;
    parameters.row_count = row_count;
    parameters.item_count = column_count * row_count;
    parameters.column_spacing = column_spacing;
    parameters.row_spacing = row_spacing;
    return editAssociativeArray(std::move(parameters));
}

bool VpCadViewport::editSelectedPolarArray(int item_count, double fill_angle)
{
    const VpAssociativeArrayData* selected_data = selectedArrayData();
    if (!selected_data || selected_data->array_type != VpArrayType::Polar || item_count < 2 ||
        item_count > 10000 || !std::isfinite(fill_angle) || std::abs(fill_angle) <= 1.0e-9 ||
        std::abs(fill_angle) > 360.0)
    {
        emit commandMessage(tr("ARRAYEDIT POLAR 需要已选择的环形关联阵列和有效项目数/填充角。"));
        return false;
    }
    VpAssociativeArrayData parameters = *selected_data;
    parameters.item_count = item_count;
    parameters.fill_angle = fill_angle;
    return editAssociativeArray(std::move(parameters));
}

bool VpCadViewport::editSelectedPathArray(int item_count, bool align_to_path)
{
    const VpAssociativeArrayData* selected_data = selectedArrayData();
    if (!selected_data || selected_data->array_type != VpArrayType::Path || item_count < 2 ||
        item_count > 10000)
    {
        emit commandMessage(tr("ARRAYEDIT PATH 需要已选择的路径关联阵列和有效项目数。"));
        return false;
    }
    VpAssociativeArrayData parameters = *selected_data;
    parameters.item_count = item_count;
    parameters.align_to_path = align_to_path;
    return editAssociativeArray(std::move(parameters));
}

bool VpCadViewport::editAssociativeArray(VpAssociativeArrayData parameters)
{
    std::vector<VpEntityRecord> results;
    std::vector<VpEntityId> existing_ids;
    if (!m_document ||
        !regenerateAssociativeArray(m_document->entities(), parameters, results, existing_ids) ||
        results.size() > 10000)
    {
        emit commandMessage(tr("ARRAYEDIT 无法重生成阵列；路径可能已删除或参数超出限制。"));
        return false;
    }
    auto transaction = m_document->beginTransaction(tr("编辑关联阵列"));
    std::vector<VpEntityId> result_ids;
    result_ids.reserve(results.size());
    const std::size_t common_count = std::min(existing_ids.size(), results.size());
    for (std::size_t index = 0; index < common_count; ++index)
    {
        transaction->replaceEntity(existing_ids[index], std::move(results[index]));
        result_ids.push_back(existing_ids[index]);
    }
    for (std::size_t index = common_count; index < results.size(); ++index)
    {
        result_ids.push_back(transaction->addEntityCopy(std::move(results[index]), true));
    }
    for (std::size_t index = common_count; index < existing_ids.size(); ++index)
    {
        transaction->removeEntity(existing_ids[index]);
    }
    transaction->commit();
    m_selected_entity_ids = std::move(result_ids);
    m_selected_entity_id = m_selected_entity_ids.empty()
                               ? std::optional<VpEntityId>()
                               : std::optional<VpEntityId>(m_selected_entity_ids.front());
    emitSelectionState();
    emit commandMessage(tr("ARRAYEDIT 已重生成关联阵列，共 %1 个实体，可用 Undo 撤销。")
                            .arg(m_selected_entity_ids.size()));
    update();
    return true;
}

void VpCadViewport::acceptArrayEditPoint(const VpPoint2d& world_point)
{
    const std::optional<VpEntityId> picked_id = entityAt(world_point);
    const VpEntityRecord* picked = picked_id ? entityById(*picked_id) : nullptr;
    if (!picked || !picked->associative_array)
    {
        emit commandMessage(tr("ARRAYEDIT 请选择关联阵列中的任意实体："));
        return;
    }
    const VpArrayId array_id = picked->associative_array->array_id;
    m_selected_entity_ids.clear();
    for (const VpEntityRecord& entity : m_document->entities())
    {
        if (entity.associative_array && entity.associative_array->array_id == array_id)
        {
            m_selected_entity_ids.push_back(entity.id);
        }
    }
    m_selected_entity_id = picked->id;
    emitSelectionState();
    emit commandMessage(
        tr("ARRAYEDIT 已选择整组阵列。输入 RECT 列 行 列距 行距、POLAR 项目数 填充角，"
           "或 PATH 项目数 ALIGN|NOALIGN。"));
    update();
}

void VpCadViewport::drawArrayEditPreview(QPainter& painter)
{
    const std::optional<VpEntityId> hovered_id = entityAt(m_cursor_world);
    const VpEntityRecord* hovered = hovered_id ? entityById(*hovered_id) : nullptr;
    if (!hovered || !hovered->associative_array)
    {
        return;
    }
    const VpArrayId array_id = hovered->associative_array->array_id;
    painter.save();
    painter.setPen(QPen(QColor(92, 214, 255), 2.0, Qt::DashLine));
    for (const VpEntityRecord& entity : m_document->entities())
    {
        if (entity.associative_array && entity.associative_array->array_id == array_id)
        {
            drawEntityGeometry(painter, entity, QColor(92, 214, 255, 72));
        }
    }
    painter.restore();
}

} // namespace Vp

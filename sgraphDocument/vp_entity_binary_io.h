#pragma once

#include "vp_entity.h"
#include "vp_result.h"

#include <QtGlobal>

class QDataStream;

namespace Vp
{

// 把图元记录写入二进制流。
void writeEntityRecord(QDataStream& stream, const VpEntityRecord& entity);
// 从二进制流读出图元记录。
VpResult<VpEntityRecord> readEntityRecord(QDataStream& stream, quint32 format_version);

// 文档加载忽略旧空间名，并在读取整个文件后统一检查流状态。
VpResult<VpEntityRecord> readDocumentEntityRecord(QDataStream& stream, quint32 format_version);

} // namespace Vp

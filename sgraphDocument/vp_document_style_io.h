#pragma once

#include "vp_dimension_style_record.h"
#include "vp_result.h"
#include "vp_text_style_record.h"

#include <QString>
#include <algorithm>
#include <vector>

class QDataStream;

namespace Vp
{

// 判断样式集合中是否已有该名称。
template <typename SStyle>
bool hasDocumentStyle(const std::vector<SStyle>& styles, const QString& style_name)
{
    return std::any_of(styles.begin(), styles.end(),
                       [&style_name](const SStyle& style)
                       {
                           return style.name.compare(style_name, Qt::CaseInsensitive) == 0;
                       });
}

// 从文件读出的文字样式与标注样式集合。
struct VpLoadedDocumentStyles
{
    std::vector<VpTextStyleRecord> text_styles{{}};
    QString current_text_style = QStringLiteral("Standard");
    std::vector<VpDimensionStyleRecord> dimension_styles{{}};
    QString current_dimension_style = QStringLiteral("Standard");
};

// 把文字与标注样式写入二进制流。
void writeDocumentStyles(QDataStream& stream, const std::vector<VpTextStyleRecord>& text_styles,
                         const QString& current_text_style,
                         const std::vector<VpDimensionStyleRecord>& dimension_styles,
                         const QString& current_dimension_style);
// 从二进制流读回文字与标注样式。
VpResult<VpLoadedDocumentStyles> readDocumentStyles(QDataStream& stream, quint32 format_version);

} // namespace Vp

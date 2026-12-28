#pragma once

#include "vp_geometry_types.h"

#include <QDataStream>

namespace Vp
{

// 写入一个二维点。
inline void writePoint(QDataStream& stream, const VpPoint2d& point)
{
    stream << point.x << point.y;
}

// 读出一个二维点。
inline void readPoint(QDataStream& stream, VpPoint2d& point)
{
    stream >> point.x >> point.y;
}

} // namespace Vp

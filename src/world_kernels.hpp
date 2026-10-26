#pragma once
#include "skate3/world_query.hpp"
namespace skate3::research::world_kernels {
void box_feature(const GpInstance&,std::uint32_t,const VectorWords&,MaximumFeature&,const VectorWords&,std::uint32_t normal_threshold,QueryOps);
SeparatingDirection triangle_box(const GpInstance&,const GpInstance&,QueryOps);
SeparatingDirection box_box(const GpInstance&,const GpInstance&,QueryOps);
std::uint32_t prism(FeaturePrism&,MaximumFeature&,MaximumFeature&,const VectorWords&,std::uint32_t normal_threshold,QueryOps);
}

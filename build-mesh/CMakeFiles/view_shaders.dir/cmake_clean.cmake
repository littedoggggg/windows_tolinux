file(REMOVE_RECURSE
  "CMakeFiles/view_shaders"
  "tess_tesc.spv"
  "tess_tese.spv"
  "tess_vert.spv"
  "view_classify_comp.spv"
  "view_emit_comp.spv"
  "view_frag.spv"
  "view_mesh_mesh.spv"
  "view_mesh_prepare_comp.spv"
  "view_prepare_comp.spv"
  "view_queue_prepare_comp.spv"
  "view_vert.spv"
)

# Per-language clean rules from dependency scanning.
foreach(lang )
  include(CMakeFiles/view_shaders.dir/cmake_clean_${lang}.cmake OPTIONAL)
endforeach()

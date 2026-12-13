# SPDX-License-Identifier: GPL-3.0-only
# Built-in registry hook (engine/control/module_registry.cmake): this folder's extra dependency.
include(${CMAKE_CURRENT_LIST_DIR}/upstream.cmake)
target_link_libraries(${module_target} PRIVATE modal_resonator_upstream)

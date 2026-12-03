#!/bin/bash

vulkan_dir="/Users/xiuhaozhong/DevEnvironments/VulkanSDK/1.4.304.0/macOS/"
shader_compiler="bin/glslc"

${vulkan_dir}${shader_compiler} shader.vert -o vert.spv
${vulkan_dir}${shader_compiler} shader.frag -o frag.spv

${vulkan_dir}${shader_compiler} yuv_generator.comp -o yuv_generator.spv
${vulkan_dir}${shader_compiler} yuv_shader.vert -o yuv_vert.spv
${vulkan_dir}${shader_compiler} yuv_shader.frag -o yuv_frag.spv
${vulkan_dir}${shader_compiler} post_process.vert -o post_process_vert.spv
${vulkan_dir}${shader_compiler} post_process.frag -o post_process_frag.spv

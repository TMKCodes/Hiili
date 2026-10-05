#!/bin/bash
glslc shaders/shader.vert -o shaders/vert.spv
glslc shaders/shader.frag -o shaders/frag.spv
glslc shaders/shadow.vert -o shaders/shadow.vert.spv
mkdir -p build
mkdir -p build/shaders
mv shaders/vert.spv build/shaders/vert.spv
mv shaders/frag.spv build/shaders/frag.spv
mv shaders/shadow.vert.spv build/shaders/shadow.vert.spv
cd build
cmake -S ../ -B .
make && ./TerraForge
cd ..
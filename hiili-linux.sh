#!/bin/bash
glslc shaders/shader.vert -o shaders/vert.spv
glslc shaders/shader.frag -o shaders/frag.spv
glslc shaders/shadow.vert -o shaders/shadow.vert.spv
glslc shaders/grass.vert -o shaders/grass.vert.spv
glslc shaders/grass.frag -o shaders/grass.frag.spv
mkdir -p build
mkdir -p build/shaders
mv shaders/vert.spv build/shaders/vert.spv
mv shaders/frag.spv build/shaders/frag.spv
mv shaders/shadow.vert.spv build/shaders/shadow.vert.spv
mv shaders/grass.vert.spv build/shaders/grass.vert.spv
mv shaders/grass.frag.spv build/shaders/grass.frag.spv
cd build
cmake -S ../ -B .
make && ./Hiili
cd ..
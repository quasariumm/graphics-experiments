# DX12 Hierarchical Z-buffer SSR rendering

## Overview
Simple screen-space reflections using a Hi-Z raymarching technique.

Builds on a simple deferred rendering pass and a Hi-Z generator.

## Sources
- Lee, S., _Screen Space Reflections : Implementation and optimization – Part 1 : Linear Tracing Method_, 2021, https://sugulee.wordpress.com/2021/01/16/performance-optimizations-for-screen-space-reflections-technique-part-1-linear-tracing-method/
- Lee, S., _Screen Space Reflections : Implementation and optimization – Part 2 : HI-Z Tracing Method_, 2021, https://sugulee.wordpress.com/2021/01/19/screen-space-reflections-implementation-and-optimization-part-2-hi-z-tracing-method/
- McGuire, M., Mara, M., Efficient GPU Screen-Space Ray Tracing, 2014, https://jcgt.org/published/0003/04/04/paper.pdf

## Usage
The `assets` folder in the repo root expects you to bring your own assets, since I'm not going to upload Sponza or Bistro to Git.

**Controls**:  
WASD - Moves the camera  
E & Q - Moves the camera up and down  
Right Click + Mouse move - Pans the camera

**Debug views/menus**:  


cmake_minimum_required(VERSION 3.20.0)
find_package(ZEPHYR REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(saadc_sampling)
target_sources(app PRIVATE src/main.c)

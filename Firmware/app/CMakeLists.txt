# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)

# Firmware/ est le manifeste west du workspace : west le découvre comme module
# Zephyr (zephyr/module.yml), ce qui fournit le board acer_core et nos bindings.

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(acer_core_app)

target_include_directories(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../include)
target_sources(app PRIVATE
  src/main.c
  src/led.c
  src/button.c
  src/lora_test.c
)

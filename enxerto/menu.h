#pragma once
#include <stdint.h>

/* The boot menu (menu.c). Returns to start iOS; "Fastboot" and "Matikan HP" do not return. */
void menu_run(uintptr_t dtb);

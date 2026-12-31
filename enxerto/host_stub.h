/* What charge.c asks of bergamota.c, which the host tests do not build. */
#include "bergamota.h"
struct bg_status bg_status;
struct bg_info bg_info;
int proses_permille(void) { return -1; }
void proses_ui(int portrait_w, int show) { (void)portrait_w; (void)show; }
void proses_ui_ulang(void) { }

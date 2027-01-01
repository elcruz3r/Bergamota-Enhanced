/* What charge.c asks of bergamota.c, which the host tests do not build. */
#include "bergamota.h"
#include "tema.h"
struct bg_status bg_status;
struct bg_info bg_info;
int proses_permille(void) { return -1; }
void proses_ui(int portrait_w, int show) { (void)portrait_w; (void)show; }
void proses_ui_ulang(void) { }
int proses_isi(struct tema_isi *isi) { (void)isi; return 0; }

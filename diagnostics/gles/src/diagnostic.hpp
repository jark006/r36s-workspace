#ifndef R36S_GLES_DIAGNOSTIC_H
#define R36S_GLES_DIAGNOSTIC_H


int scene_run();
int scene_self_test();
int probe_run(bool benchmark, const char *font_path);
int probe_self_test();
int pipeline_run(const char *font_path);

#endif

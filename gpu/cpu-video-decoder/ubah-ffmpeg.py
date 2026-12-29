"""ubah-ffmpeg.py FFMPEG_DIR: two hooks in the frame threading code (LGPL change, kept here so it can be republished).
FFmpeg returns pictures in display order, thread_count-1 packets late; a VideoToolbox decoder may not hold frames back.
The hooks tell inti.c when a packet was handed to a worker and when that worker has finished it."""
import sys
p=sys.argv[1]+'/libavcodec/pthread_frame.c'; s=open(p).read()
if 'dekoder_selesai' in s: sys.exit('already changed')
def ganti(a,b):
    global s
    assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
ganti('static attribute_align_arg void *frame_worker_thread(void *arg)\n','/* in gpu/cpu-video-decoder/inti.c */\nvoid dekoder_mulai(void *kerja);\nvoid dekoder_selesai(void *kerja);\n\nstatic attribute_align_arg void *frame_worker_thread(void *arg)\n')
ganti('''        ret = 0;
        while (ret >= 0) {
            AVFrame *frame;
''','''        void *kerja = p->avpkt->opaque;
        ret = 0;
        while (ret >= 0) {
            AVFrame *frame;
''')
ganti('''alloc_fail:
        if (p->hwaccel_serializing) {''','''alloc_fail:
        dekoder_selesai(kerja);
        if (p->hwaccel_serializing) {''')
ganti('''    atomic_store(&p->state, STATE_SETTING_UP);
    pthread_cond_signal(&p->input_cond);''','''    dekoder_mulai(p->avpkt->opaque);
    atomic_store(&p->state, STATE_SETTING_UP);
    pthread_cond_signal(&p->input_cond);''')
open(p,'w').write(s)

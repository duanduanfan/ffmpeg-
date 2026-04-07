#include <stdio.h>
#include <libavutil/log.h>
#include <libavutil/avutil.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>

static void savePic(unsigned char *buf, int linesize,
     int width, int height, char *name) 
{
    FILE *f;

    f = fopen(name, "wb");
    fprintf(f, "P5\n%d %d\n%d\n", width, height, 255);
    for(int i = 0; i < height; i ++) {
        fwrite(buf + i * linesize, 1, width, f);
    }
    fclose(f);
}

static int decode(AVCodecContext *ctx, AVFrame *frame,
     AVPacket *pkt, const char *fileName)
{
    int ret = -1;
    char buf[1024];

    ret = avcodec_send_packet(ctx, pkt);
    if(ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to send frame to decoder \n");
        goto _END;
    }

    if(pkt) {
        av_packet_unref(pkt);
    }

    while(ret >= 0) {
        ret = avcodec_receive_frame(ctx, frame);
        if(ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            return 0;
        } else if(ret < 0) {
            return -1; // 退出程序
        }

        snprintf(buf, sizeof(buf), "%s-%d", fileName, ctx->frame_num);
        savePic(frame->data[0], frame->linesize[0], frame->width, frame->height, buf);
        av_frame_unref(frame);
    }

_END:
    return 0;
}

int main(int argc, char *argv[]) 
{
    int ret = -1, idx = -1;
    char *src;
    char *dst;

    const AVCodec *codec = NULL;

    AVCodecContext *ctx = NULL;
    AVFormatContext *pFmtCtx = NULL;

    AVStream *inStream = NULL;
    AVFrame *frame = NULL;

    AVPacket *pkt;


    av_log_set_level(AV_LOG_DEBUG);
    if(argc < 3) {
        av_log(NULL, AV_LOG_INFO, "arguments must be more than 2\n");
        exit(-1);
    }
    src = argv[1];
    dst = argv[2];

    // 2. 打开媒体文件
    if((ret = avformat_open_input(&pFmtCtx, src, NULL, NULL)) < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to open input file: %s\n",
             av_err2str(ret));
        exit(-1);
    }

    // 从多媒体文件中找到视频流
    idx = av_find_best_stream(pFmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if(idx < 0) {
        av_log(pFmtCtx, AV_LOG_ERROR, "Does not include video stream\n");
        goto _ERROR;
    }

    inStream = pFmtCtx->streams[idx];
    // 2 查找解码器
    codec = avcodec_find_decoder(inStream->codecpar->codec_id);
    if(!codec) {
        av_log(NULL, AV_LOG_ERROR, "Could not find lib264\n");
        goto _ERROR;
    }

    // 3 创建解码器上下文
    ctx = avcodec_alloc_context3(codec);
    if(!ctx) {
        av_log(NULL, AV_LOG_ERROR, "NOMEMORY\n");
        goto _ERROR;
    }

    avcodec_parameters_to_context(ctx, inStream->codecpar);

    ret = avcodec_open2(ctx, codec, NULL);
    if(ret < 0) {
        av_log(ctx, AV_LOG_ERROR, "Don't open codec: %s \n",
             av_err2str(ret));
             goto _ERROR;
    }

    // 7 创建AVFrame
    frame = av_frame_alloc();
    if(!frame) {
        av_log(NULL, AV_LOG_ERROR, "NO MEMORY\n");
        goto _ERROR;
    }

    // 8 创建AVPacket
    pkt = av_packet_alloc();
    if(!pkt) {
        av_log(NULL, AV_LOG_ERROR, "NO MEMORY!\n");
        goto _ERROR;
    }


    // 从源多媒体文件中读到视频数据到目的文件中
    while(av_read_frame(pFmtCtx, pkt) >= 0) {
        if(pkt->stream_index == idx) {
            decode(ctx, frame, pkt, dst);
        }
    }
    
    decode(ctx, frame, NULL, dst);

    // 将申请的资源释放掉

_ERROR:
    if(pFmtCtx) {
        avformat_close_input(&pFmtCtx);
        pFmtCtx = NULL;
    }

    if(ctx) {
        avcodec_free_context(&ctx);
        ctx = NULL;
    }

    if(frame) {
        av_frame_free(&frame);
        frame = NULL;
    }

    if(pkt) {
        av_packet_free(&pkt);
        pkt = NULL;
    }

    printf("Hello World!\n");
    return 0;
}
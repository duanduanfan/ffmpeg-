#include <stdio.h>
#include <stdlib.h>
#include <libavutil/log.h>
#include <libavutil/opt.h>
#include <libavcodec/avcodec.h>
#include <libavutil/samplefmt.h>

static int select_best_sample_rate(const AVCodec *codec)
{
    const int *p;
    int best_samplerate = 0;

    if(!codec->supported_samplerates) {
        return 44100;
    }
    p = codec->supported_samplerates;
    while(*p) {
        if(!best_samplerate || abs(44100 - *p) < abs(44100 - best_samplerate)) {
            best_samplerate = *p;
        }
        p ++;
    }
    return best_samplerate;
}

static int check_sample_fmt(const AVCodec *codec, enum AVSampleFormat sample_fmt) 
{
    const enum AVSampleFormat *p = codec->sample_fmts;

    while(*p != AV_SAMPLE_FMT_NONE) {
        if(*p == sample_fmt) {
            return 1;
        }
        p ++;
    }
    return 0;
}

static int encode(AVCodecContext *ctx, AVFrame *frame,
     AVPacket *pkt, FILE *out)
{
    int ret = -1;
    ret = avcodec_send_frame(ctx, frame);
    if(ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to send frame to encoder \n");
        goto _END;
    }

    while(ret >= 0) {
        ret = avcodec_receive_packet(ctx, pkt);
        if(ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            return 0;
        } else if(ret < 0) {
            return -1; // 退出程序
        }

        fwrite(pkt->data, 1, pkt->size, out);
        av_packet_unref(pkt);
    }
_END:
    return 0;
}

int main(int argc, char *argv[])
{
    int ret = -1;
    char *dst = NULL;
    char *codecName = NULL;

    FILE *f = NULL;

    const AVCodec *codec = NULL;

    AVCodecContext *ctx = NULL;

    void *samples = NULL;

    AVFrame *frame = NULL;
    AVPacket *pkt = NULL;

    av_log_set_level(AV_LOG_DEBUG);
    // 1 输入参数
    if(argc < 2) {
        av_log(NULL, AV_LOG_ERROR, "arguments must be more than 1\n");
        goto _ERROR;
    }

    dst = argv[1];
    // codecName = argv[2];

    // 2 查找编码器
    // codec = avcodec_find_encoder_by_name("libfdk_aac");
    codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if(!codec) {
        av_log(NULL, AV_LOG_ERROR, "Codec '%s' not found\n", codecName);
        goto _ERROR;
    }

    // 3 创建编码器上下文
    ctx = avcodec_alloc_context3(codec);
    if(!ctx) {
        av_log(NULL, AV_LOG_ERROR, "NOMEMORY\n");
        goto _ERROR;
    }

    // 4 设置编码器参数
    // 设置码率
    ctx->bit_rate = 64000;

    // 设置采样格式
    // ctx->sample_fmt = AV_SAMPLE_FMT_S16;
     ctx->sample_fmt = AV_SAMPLE_FMT_FLTP;
    // 检查编码器是否支持采样格式
   if(!check_sample_fmt(codec, ctx->sample_fmt)) {
        av_log(NULL, AV_LOG_ERROR, "Encoder does not support sample format\n");
        goto _ERROR;
   }

   // 设置采样率
   ctx->sample_rate = select_best_sample_rate(codec);
//    av_channel_layout_copy(&ctx->ch_layout, &(AVChannelLayout)AV_CHANNEL_LAYOUT_STEREO);
    av_channel_layout_copy(&ctx->ch_layout, &(AVChannelLayout)AV_CHANNEL_LAYOUT_MONO);


    // 5 编码器与编码器上下文绑定到一起
    ret = avcodec_open2(ctx, codec, NULL);
    if(ret < 0) {
        av_log(ctx, AV_LOG_ERROR, "Don't open codec: %s \n",
             av_err2str(ret));
             goto _ERROR;
    }

    // 6 创建输出文件
    f = fopen(dst, "wb");
    if(!f) {
        av_log(NULL, AV_LOG_ERROR, "Don't open file:%s", dst);
        goto _ERROR;
    }

    // 7 创建AVFrame
    frame = av_frame_alloc();
    if(!frame) {
        av_log(NULL, AV_LOG_ERROR, "NO MEMORY\n");
        goto _ERROR;
    }
    frame->nb_samples = ctx->frame_size;
    frame->format = ctx->sample_fmt;
    av_channel_layout_copy(&frame->ch_layout, &ctx->ch_layout);

    ret = av_frame_get_buffer(frame, 0);
    if(ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Could not allocate the video frame\n");
        goto _ERROR;
    }

    // 8 创建AVPacket
    pkt = av_packet_alloc();
    if(!pkt) {
        av_log(NULL, AV_LOG_ERROR, "NO MEMORY!\n");
        goto _ERROR;
    }

    // 9 生成视频内容
    float t = 0;
    float tincr = 2 * M_PI * 440.0 / ctx->sample_rate;
    for(int i = 0; i < 200; i++) {
        ret = av_frame_make_writable(frame);
        if(ret < 0) {
            av_log(NULL, AV_LOG_ERROR, "Could not allocate space!\n");
            goto _ERROR;
        }

        // 针对 planar float 格式填充音频数据
        if (ctx->sample_fmt == AV_SAMPLE_FMT_FLTP) {
            for (int ch = 0; ch < ctx->ch_layout.nb_channels; ch++) {
                float *buf = (float *)frame->data[ch];
                for (int j = 0; j < ctx->frame_size; j++) {
                    buf[j] = (float)(sin(t + ch * 0.1) * 0.1); // 生成简单正弦波
                }
            }
            t += ctx->frame_size * tincr;
        } else if (ctx->sample_fmt == AV_SAMPLE_FMT_S16) {
            for (int ch = 0; ch < ctx->ch_layout.nb_channels; ch++) {
                int16_t *buf = (int16_t *)frame->data[ch];
                for (int j = 0; j < ctx->frame_size; j++) {
                    buf[j] = (int16_t)(sin(t + ch * 0.1) * 10000);
                }
            }
            t += ctx->frame_size * tincr;
        } else {
            av_log(NULL, AV_LOG_ERROR, "Unsupported sample format for data fill!\n");
            goto _ERROR;
        }

        encode(ctx, frame, pkt, f);
    }

    // 10 编码
    encode(ctx, NULL, pkt, f);

_ERROR:
    if(ctx) {
        avcodec_free_context(&ctx);
    }

    if(frame) {
        av_frame_free(&frame);
    }

    if(pkt) {
        av_packet_free(&pkt);
    }

    if(f) {
        fclose(f);
    }
    return 0;
}
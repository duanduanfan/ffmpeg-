#include <stdio.h>
#include <libavformat/avformat.h>


int main(int argc, char *argv[])
{
    int ret = -1;
    int video_idx = -1;
    int audio_idx = -1;
    int stream_idx = 0;
    int64_t pts_video_start = -1;
    int64_t dts_video_start = -1;
    int64_t pts_audio_start = -1;
    int64_t dts_audio_start = -1;
    char *video_src = NULL;
    char *audio_src = NULL;
    char *dst = NULL;

    double starttime = 0.0;
    double endtime = 0.0;

    AVFormatContext *vFmtCtx = NULL;
    AVFormatContext *aFmtCtx = NULL;
    AVFormatContext *oFmtCtx = NULL;

    AVStream *outVideoStream = NULL;
    AVStream *outAudioStream = NULL;
    AVStream *inVideoStream = NULL;
    AVStream *inAudioStream = NULL;

    AVPacket video_pkt, audio_pkt;

    av_log_set_level(AV_LOG_INFO);

    if(argc < 6) {
        av_log(NULL, AV_LOG_INFO, "arguments must be more than 5\n");
        exit(-1);
    }

    video_src = argv[1];
    audio_src = argv[2];
    dst = argv[3];
    starttime = atof(argv[4]);
    endtime = atof(argv[5]);

    ret = avformat_open_input(&vFmtCtx, video_src, NULL, NULL);
    if(ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to open video input file: %s\n",
             av_err2str(ret));
        goto _ERROR;
    }
    ret = avformat_open_input(&aFmtCtx, audio_src, NULL, NULL);
    if(ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to open audio input file: %s\n",
             av_err2str(ret));
        goto _ERROR;
    }

    video_idx = av_find_best_stream(vFmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if(video_idx < 0) {
        av_log(vFmtCtx, AV_LOG_ERROR, "Does not include video stream\n");
        goto _ERROR;
    }
    audio_idx = av_find_best_stream(aFmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if(audio_idx < 0) {
        av_log(aFmtCtx, AV_LOG_ERROR, "Does not include audio stream\n");
        goto _ERROR;
    }

    ret = avformat_alloc_output_context2(&oFmtCtx, NULL, NULL, dst);
    if(ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "%s\n", av_err2str(ret));
        goto _ERROR;
    }

    inVideoStream = vFmtCtx->streams[video_idx];
    outVideoStream = avformat_new_stream(oFmtCtx, NULL);
    if(!outVideoStream) {
        av_log(oFmtCtx, AV_LOG_ERROR, "NO MEMORY!\n");
        goto _ERROR;
    }
    avcodec_parameters_copy(outVideoStream->codecpar, inVideoStream->codecpar);
    outVideoStream->codecpar->codec_tag = 0;

    inAudioStream = aFmtCtx->streams[audio_idx];
    outAudioStream = avformat_new_stream(oFmtCtx, NULL);
    if(!outAudioStream) {
        av_log(oFmtCtx, AV_LOG_ERROR, "NO MEMORY!\n");
        goto _ERROR;
    }
    avcodec_parameters_copy(outAudioStream->codecpar, inAudioStream->codecpar);
    outAudioStream->codecpar->codec_tag = 0;

    ret = avio_open2(&oFmtCtx->pb, dst, AVIO_FLAG_WRITE, NULL, NULL);
    if(ret < 0) {
        av_log(oFmtCtx, AV_LOG_ERROR, "%s\n", av_err2str(ret));
        goto _ERROR;
    }

    ret = avformat_write_header(oFmtCtx, NULL);
    if(ret < 0) {
        av_log(oFmtCtx, AV_LOG_ERROR, "%s\n", av_err2str(ret));
        goto _ERROR;
    }

    ret = av_seek_frame(vFmtCtx, -1, starttime * AV_TIME_BASE, AVSEEK_FLAG_BACKWARD);
    if(ret < 0) {
        av_log(vFmtCtx, AV_LOG_ERROR, "%s\n", av_err2str(ret));
        goto _ERROR;
    }

    ret = av_seek_frame(aFmtCtx, -1, starttime * AV_TIME_BASE, AVSEEK_FLAG_BACKWARD);
    if(ret < 0) {
        av_log(aFmtCtx, AV_LOG_ERROR, "%s\n", av_err2str(ret));
        goto _ERROR;
    }

    // 先写视频帧
    while(av_read_frame(vFmtCtx, &video_pkt) >= 0) {
        if(video_pkt.stream_index == video_idx) {
            if(video_pkt.pts * av_q2d(inVideoStream->time_base) > endtime) {
                av_log(NULL, AV_LOG_INFO, "video endtime reached\n");
                break;
            }
            if (pts_video_start == -1 && video_pkt.pts > 0) {
                pts_video_start = video_pkt.pts;
            }

            if (dts_video_start == -1 && video_pkt.dts > 0) {
                dts_video_start = video_pkt.dts;
            }

            video_pkt.pts -= pts_video_start;
            video_pkt.dts -= dts_video_start;
            if(video_pkt.pts < video_pkt.dts) {
                video_pkt.pts = video_pkt.dts;
            }
            av_packet_rescale_ts(&video_pkt, inVideoStream->time_base,
                 outVideoStream->time_base);
            video_pkt.stream_index = 0; // 视频流固定为0
            video_pkt.pos = -1;
            av_interleaved_write_frame(oFmtCtx, &video_pkt);
        } 
        av_packet_unref(&video_pkt);
    }

    // 再写音频帧
    while(av_read_frame(aFmtCtx, &audio_pkt) >= 0) {
        if(audio_pkt.stream_index == audio_idx) {
            if(audio_pkt.pts * av_q2d(inAudioStream->time_base) > endtime) {
                av_log(NULL, AV_LOG_INFO, "audio endtime reached\n");
                break;
            }
            
            if (pts_audio_start == -1 && audio_pkt.pts > 0) {
                pts_audio_start = audio_pkt.pts;
            }

            if (dts_audio_start == -1 && audio_pkt.dts > 0) {
                dts_audio_start = audio_pkt.dts;
            }

            audio_pkt.pts -= pts_audio_start;
            audio_pkt.dts -= dts_audio_start;
            if(audio_pkt.pts < audio_pkt.dts) {
                audio_pkt.pts = audio_pkt.dts;
            }
            av_packet_rescale_ts(&audio_pkt, inAudioStream->time_base,
                 outAudioStream->time_base);
            audio_pkt.stream_index = 1; // 音频流固定为1
            audio_pkt.pos = -1;
            av_interleaved_write_frame(oFmtCtx, &audio_pkt);
        } 
        av_packet_unref(&audio_pkt);
    }

    av_write_trailer(oFmtCtx);

_ERROR:
    if(vFmtCtx) {
        avformat_close_input(&vFmtCtx);
        vFmtCtx = NULL;
    }
    if(aFmtCtx) {
        avformat_close_input(&aFmtCtx);
        aFmtCtx = NULL;
    }
    if(oFmtCtx) {
        avformat_free_context(oFmtCtx);
        oFmtCtx = NULL;
    }
    printf("Hello World!\n");

    return 0;
}
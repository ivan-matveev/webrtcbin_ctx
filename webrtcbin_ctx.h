// SPDX-FileCopyrightText: 2022 Ivan Matveev <imatveev13@yandex.ru>
// SPDX-License-Identifier: MIT

#ifndef WEBRTCBIN_CTX_H
#define WEBRTCBIN_CTX_H

#include "job_queue.h"
#include "log.h"

#include <gst/gst.h>
#include <gst/sdp/sdp.h>

#define GST_USE_UNSTABLE_API
#include <gst/webrtc/webrtc.h>

#include <atomic>
#include <cassert>
#include <condition_variable>
// #include <chrono>
#include <list>
#include <functional>
#include <string>
#include <thread>

struct scoped_action_t
{
    scoped_action_t(std::function<void()> action)
    :action_(action)
    {}

    ~scoped_action_t()
    {
        action_();
    }

    std::function<void()> action_ = [](){};
};
#define CONCAT_HELP(X1, X2) X1##X2
#define CONCAT(X1, X2) CONCAT_HELP(X1, X2)
#define SCOPED_ACTION(ACT) scoped_action_t CONCAT(act_, __LINE__)(ACT)

struct ice_candidate_t
{
    unsigned int sdpmlineindex;
    std::string candidate;
};

struct pipeline_config_t
{
    const char* videosrc = "videotestsrc is-live=true pattern=ball ";
    const char* audiosrc = "audiotestsrc is-live=true wave=red-noise ";
};

struct webrtc_ctx_t
{
    bool init(const pipeline_config_t& pipeline_config);
    void run();

    GstWebRTCSessionDescription* create_offer();
    GstWebRTCSessionDescription* create_answer();

    void wait_on_negotiation_needed();

    void set_local_description_(GstWebRTCSessionDescription* sdp);
    void set_remote_description_(GstWebRTCSessionDescription *sdp);
    void set_remote_description_offer_(GstSDPMessage *sdp);
    void set_remote_description_answer_(GstSDPMessage *sdp);
    void add_ice_candidate(int sdpmlineindex, const char* candidate);

    GstWebRTCSignalingState signaling_state();
    GstWebRTCSessionDescription* remote_description();
    GstWebRTCSessionDescription* pending_remote_description();

    void on_negotiation_needed_(GstElement *element, gpointer user_data);
    void on_ice_candidate_(GstElement *webrtc, guint sdpmlineindex, gchar *candidate, gpointer user_data);
    void on_data_channel_(GstElement *webrtc, GObject *data_channel, gpointer user_data);
    void on_pad_added_(GstElement *webrtc, GstPad *pad, gpointer user_data);
    void on_decodebin_pad_added_(GstElement *decodebin, GstPad *pad, gpointer user_data);

    void handle_media_stream(GstPad *pad, GstElement *pipe, const char *convert_name, const char *sink_name);

    static void on_data_channel(GstElement *webrtc, GObject *data_channel, gpointer user_data) {
        (reinterpret_cast<webrtc_ctx_t*>(user_data))->on_data_channel_(webrtc, data_channel, user_data);
    }
    static void on_ice_candidate(GstElement *webrtc, guint sdpmlineindex,
        gchar *candidate, gpointer user_data) {
        (reinterpret_cast<webrtc_ctx_t*>(user_data))->on_ice_candidate_(webrtc, sdpmlineindex,
        candidate, user_data);
    }
    static void on_negotiation_needed(GstElement *element, gpointer user_data) {
        (reinterpret_cast<webrtc_ctx_t*>(user_data))->on_negotiation_needed_(element, user_data);
    }
    static void on_new_transceiver(GstElement *element, GstWebRTCRTPTransceiver * candidate, gpointer user_data) {
        LOG("unimplemented");
    }
    static void prepare_data_channel(GstElement *element, GstWebRTCDataChannel * channel, gboolean is_local, gpointer user_data)
    {
        LOG("unimplemented");
    }
    static void request_aux_sender(GstElement *element, GstWebRTCDTLSTransport * dtls_transport, gpointer user_data)
    {
        LOG("unimplemented");
    }
    static void request_post_rtp_aux_sender(GstElement *element, GstWebRTCDTLSTransport * dtls_transport, gpointer user_data)
    {
        LOG("unimplemented");
    }

    static void on_pad_added(GstElement *webrtc, GstPad *pad, gpointer user_data) {
        (reinterpret_cast<webrtc_ctx_t*>(user_data))->on_pad_added_(webrtc, pad, user_data);
    }
    static void on_decodebin_pad_added(GstElement *decodebin, GstPad *pad, gpointer user_data) {
        (reinterpret_cast<webrtc_ctx_t*>(user_data))->on_decodebin_pad_added_(decodebin, pad, user_data);
    }
    
    static void data_channel_on_error(GObject *dc, gpointer user_data) { LOG("unimplemented"); }
    static void data_channel_on_open(GObject *dc, gpointer user_data) { LOG("unimplemented"); }
    static void data_channel_on_close(GObject *dc, gpointer user_data) { LOG("unimplemented"); }
    static void data_channel_on_message_string(GObject *dc, gchar *str, gpointer user_data) { LOG("unimplemented"); }

    const char* name_ = ""; // for debug logs
    job_queue_t job_queue_;
    std::mutex mutex_;
    std::condition_variable condvar_;

    GstElement *pipeline_ = nullptr;
    GstElement *webrtc_ = nullptr;
    std::atomic<GMainContext*> g_context_ = nullptr;
    std::atomic<GstWebRTCSessionDescription*> created_answer_ = nullptr;
    std::list<ice_candidate_t> ice_candidate_local_list_;
};

#endif // WEBRTCBIN_CTX_H

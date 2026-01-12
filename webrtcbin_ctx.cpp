// SPDX-FileCopyrightText: 2022 Ivan Matveev <imatveev13@yandex.ru>
// SPDX-License-Identifier: MIT

#include "webrtcbin_ctx.h"
#include "webrtcbin_util.h"
#include "magic_enum.hpp"

GstElement* pipeline(const pipeline_config_t& pipeline_config)
{
    GError *error = nullptr;
    std::string pipeline_str =
        "webrtcbin bundle-policy=max-bundle name=sendrecv ";
    pipeline_str += pipeline_config.videosrc + std::string(" ! ");
    pipeline_str += 
        "videoconvert ! "
        "queue ! "
        "vp8enc deadline=1 ! rtpvp8pay ! "
        "queue ! "
        "application/x-rtp,media=video,encoding-name=VP8,payload=96 ! "
        "sendrecv. ";
    pipeline_str += pipeline_config.audiosrc + std::string(" ! ");
    pipeline_str +=
        "audioconvert ! audioresample ! "
        "queue ! "
        "opusenc ! "
        "rtpopuspay ! "
        "queue ! "
        "application/x-rtp,media=audio,encoding-name=OPUS,payload=97 ! "
        "sendrecv. ";
    LOGPP(pipeline_str);
    GstElement* pipeline = gst_parse_launch(pipeline_str.c_str(), &error);

    if (error)
        LOGPP(error->message);

    return pipeline;
}

bool webrtc_ctx_t::init(const pipeline_config_t& pipeline_config)
{
    LOGPP(name_);
    GError *error = nullptr;

    pipeline_ = pipeline(pipeline_config);
    assert(pipeline_);

    if (error)
    {
        LOG("failed: gst_parse_launch(): %s", error->message);
        g_error_free(error);
        return false;
    }

    webrtc_ = gst_bin_get_by_name(GST_BIN(pipeline_), "sendrecv");

    assert(webrtc_ != nullptr);

    g_signal_connect(webrtc_, "on-negotiation-needed", G_CALLBACK(webrtc_ctx_t::on_negotiation_needed), this);
    g_signal_connect(webrtc_, "on-ice-candidate", G_CALLBACK(webrtc_ctx_t::on_ice_candidate), this);

    g_signal_connect(webrtc_, "on-data-channel", G_CALLBACK(webrtc_ctx_t::on_data_channel), this);
    g_signal_connect(webrtc_, "pad-added", G_CALLBACK(webrtc_ctx_t::on_pad_added), this);

    return true;
}

int g_context_func(gpointer user_data)
{
    webrtc_ctx_t* webrtc = (webrtc_ctx_t*)user_data;
    while(webrtc->job_queue_.exec_one()){  LOGPP(webrtc->name_); }
    return G_SOURCE_REMOVE; // 0
}

void webrtc_ctx_t::run()
{
    GstBus *bus = gst_element_get_bus(pipeline_);
    assert(bus);
    SCOPED_ACTION([&](){ gst_object_unref(bus); });
    gst_element_set_state(pipeline_, GST_STATE_PLAYING);
    while (true)
    {
        GstMessage* msg = gst_bus_timed_pop_filtered(bus, 10 * GST_MSECOND, GST_MESSAGE_ANY);
        if (g_context_.load())
            g_main_context_invoke(g_context_.load(), g_context_func, this);
        if (msg == nullptr)
            continue;
        SCOPED_ACTION([&](){ gst_message_unref(msg); });
    }
}

GstWebRTCSessionDescription* webrtc_ctx_t::create_offer()
{
    return job_queue_.invoke_blocking<GstWebRTCSessionDescription*>(::create_offer, webrtc_);
}

GstWebRTCSessionDescription* webrtc_ctx_t::create_answer()
{
    return created_answer_;
    // TODO
    // Create answer like this does not work. I do not know why.
    // The logs complain that some promise does not have "offer"
//     return job_queue_.invoke_blocking<GstWebRTCSessionDescription*>(::create_answer, webrtc_);
}

void webrtc_ctx_t::set_local_description_(GstWebRTCSessionDescription* sdp)
{
    assert(sdp);
    LOGPP(name_ << ":" << magic_enum::enum_name(sdp->type));
    job_queue_.invoke_blocking(::set_local_description, webrtc_, sdp);
}

void on_answer_created_(GstPromise *promise, gpointer user_data)
{
    webrtc_ctx_t* webrtc = (webrtc_ctx_t*)user_data;
    LOGPP(webrtc->name_ << ":" << magic_enum::enum_name(::signaling_state(webrtc->webrtc_)));
    assert(promise != nullptr);

    g_assert_cmphex(gst_promise_wait(promise), ==, GST_PROMISE_RESULT_REPLIED);
    const GstStructure *reply = gst_promise_get_reply(promise);
    GstWebRTCSessionDescription *answer = nullptr;
    gst_structure_get(reply, "answer", GST_TYPE_WEBRTC_SESSION_DESCRIPTION, &answer, NULL);
    assert(answer != nullptr);
    gst_promise_unref(promise);
    webrtc->created_answer_ = answer;

    promise = gst_promise_new();
    g_signal_emit_by_name(webrtc->webrtc_, "set-local-description", answer, promise);
    gst_promise_interrupt(promise);
    gst_promise_unref(promise);
}

void on_remote_offer_set_(GstPromise *promise, gpointer user_data)
{
    webrtc_ctx_t* webrtc = (webrtc_ctx_t*)user_data;
    LOGPP(webrtc->name_ << ":" << magic_enum::enum_name(::signaling_state(webrtc->webrtc_)));
    promise = gst_promise_new_with_change_func(on_answer_created_, user_data, NULL);
    g_signal_emit_by_name(webrtc->webrtc_, "create-answer", NULL, promise);
}

void on_remote_answer_set_(GstPromise *promise, gpointer user_data)
{
    webrtc_ctx_t* webrtc = (webrtc_ctx_t*)user_data;
    LOGPP(webrtc->name_ << ":" << magic_enum::enum_name(::signaling_state(webrtc->webrtc_)));
}

void webrtc_ctx_t::set_remote_description_(GstWebRTCSessionDescription *sdp)
{
    assert(sdp);
    LOGPP(name_ << ":" << magic_enum::enum_name(sdp->type));
    GstPromise *promise;
    if (sdp->type == GST_WEBRTC_SDP_TYPE_OFFER)
        promise = gst_promise_new_with_change_func(on_remote_offer_set_, this, NULL);
    else
        promise = gst_promise_new_with_change_func(on_remote_answer_set_, this, NULL);
    job_queue_.invoke_blocking(::set_remote_description_promise, webrtc_, sdp, promise);
    g_assert_cmphex(gst_promise_wait(promise), ==, GST_PROMISE_RESULT_REPLIED);
    gst_promise_unref(promise);
}

void webrtc_ctx_t::set_remote_description_offer_(GstSDPMessage *sdp)
{
    assert(sdp);
    LOGPP(name_ << ":" << magic_enum::enum_name(signaling_state()));
    GstWebRTCSessionDescription *sdp_dsc = gst_webrtc_session_description_new(GST_WEBRTC_SDP_TYPE_OFFER, sdp);
    set_remote_description_(sdp_dsc);
    gst_webrtc_session_description_free(sdp_dsc);
}

void webrtc_ctx_t::set_remote_description_answer_(GstSDPMessage *sdp)
{
    assert(sdp);
    LOGPP(name_ << ":" << magic_enum::enum_name(signaling_state()));
    GstWebRTCSessionDescription *sdp_dsc = gst_webrtc_session_description_new(GST_WEBRTC_SDP_TYPE_ANSWER, sdp);
    set_remote_description_(sdp_dsc);
    gst_webrtc_session_description_free(sdp_dsc);
}

void webrtc_ctx_t::add_ice_candidate(int sdpmlineindex, const char* candidate)
{
    LOGPP(name_ << ":" << sdpmlineindex << ":" << candidate);
    job_queue_.invoke_blocking(::add_ice_candidate, webrtc_, sdpmlineindex, candidate);
}

GstWebRTCSignalingState webrtc_ctx_t::signaling_state()
{
    return job_queue_.invoke_blocking<GstWebRTCSignalingState>(::signaling_state, webrtc_);
}

GstWebRTCSessionDescription* webrtc_ctx_t::remote_description()
{
    return job_queue_.invoke_blocking<GstWebRTCSessionDescription*>(::remote_description, webrtc_);
}

GstWebRTCSessionDescription* webrtc_ctx_t::pending_remote_description()
{
    return job_queue_.invoke_blocking<GstWebRTCSessionDescription*>(::pending_remote_description, webrtc_);
}

void webrtc_ctx_t::on_negotiation_needed_(GstElement *element, gpointer user_data)
{
    LOGPP(name_);
    g_context_.store(g_main_context_default());
    LOG("%s:%p", name_, g_context_.load());

    std::unique_lock lock(mutex_);
    condvar_.notify_all();
}

void webrtc_ctx_t::wait_on_negotiation_needed()
{
    std::unique_lock lock(mutex_);
    condvar_.wait(lock, [this]() { return g_context_.load() != nullptr; });
    LOG("%s:%p", name_, g_context_.load());
}

void webrtc_ctx_t::on_ice_candidate_(GstElement *webrtc, guint sdpmlineindex,
    gchar *candidate, gpointer user_data)
{
    LOGPP(name_ << ":" << magic_enum::enum_name(signaling_state()));
    ice_candidate_local_list_.push_back({sdpmlineindex, candidate});
    condvar_.notify_all();
}

void webrtc_ctx_t::on_pad_added_(GstElement *webrtc, GstPad *pad, gpointer user_data)
{
    LOGPP(name_ << ":" << magic_enum::enum_name(signaling_state()));
    GstElement *decodebin;
    GstPad *sinkpad;

    if (GST_PAD_DIRECTION(pad) != GST_PAD_SRC)
        return;

    decodebin = gst_element_factory_make("decodebin", NULL);
    g_signal_connect(decodebin, "pad-added", G_CALLBACK(on_decodebin_pad_added), this);
    gst_bin_add(GST_BIN(pipeline_), decodebin);
    gst_element_sync_state_with_parent(decodebin);

    sinkpad = gst_element_get_static_pad(decodebin, "sink");
    gst_pad_link(pad, sinkpad);
    gst_object_unref(sinkpad);
}

void webrtc_ctx_t::on_data_channel_(GstElement *webrtc, GObject *data_channel, gpointer user_data)
{
    LOGPP(name_ << ":" << magic_enum::enum_name(signaling_state()));
    g_signal_connect(data_channel, "on-error", G_CALLBACK(webrtc_ctx_t::data_channel_on_error), this);
    g_signal_connect(data_channel, "on-open", G_CALLBACK(webrtc_ctx_t::data_channel_on_open), this);
    g_signal_connect(data_channel, "on-close", G_CALLBACK(webrtc_ctx_t::data_channel_on_close), this);
    g_signal_connect(data_channel, "on-message-string", G_CALLBACK(webrtc_ctx_t::data_channel_on_message_string), this);
}

void webrtc_ctx_t::on_decodebin_pad_added_(GstElement *decodebin, GstPad *pad, gpointer user_data)
{
    LOGPP(name_ << ":" << magic_enum::enum_name(signaling_state()));
    GstCaps *caps;
    const gchar *name;

    if (!gst_pad_has_current_caps(pad))
    {
        LOG("Pad '%s' has no caps, can't do anything, ignoring", GST_PAD_NAME(pad));
        return;
    }

    caps = gst_pad_get_current_caps(pad);
    name = gst_structure_get_name(gst_caps_get_structure(caps, 0));

    if (g_str_has_prefix(name, "video"))
        handle_media_stream(pad, pipeline_, "videoconvert", "autovideosink");
    else if (g_str_has_prefix(name, "audio"))
        handle_media_stream(pad, pipeline_, "audioconvert", "autoaudiosink");
    else
        LOG("Unknown pad %s, ignoring", GST_PAD_NAME(pad));

    gst_caps_unref(caps);
}

void webrtc_ctx_t::handle_media_stream(GstPad *pad, GstElement *pipe, const char *convert_name, const char *sink_name)
{
    GstPad *qpad;
    GstElement *q, *conv, *resample, *sink;
    GstPadLinkReturn ret;

    LOG("%s: Trying to handle stream with %s ! %s", name_, convert_name, sink_name);

    q = gst_element_factory_make("queue", NULL);
    g_assert_nonnull(q);
    conv = gst_element_factory_make(convert_name, NULL);
    g_assert_nonnull(conv);
    sink = gst_element_factory_make(sink_name, NULL);
    g_assert_nonnull(sink);

    if (g_strcmp0(convert_name, "audioconvert") == 0)
    {
        resample = gst_element_factory_make("audioresample", NULL);
        g_assert_nonnull(resample);
        gst_bin_add_many(GST_BIN(pipe), q, conv, resample, sink, NULL);
        gst_element_sync_state_with_parent(q);
        gst_element_sync_state_with_parent(conv);
        gst_element_sync_state_with_parent(resample);
        gst_element_sync_state_with_parent(sink);
        gst_element_link_many(q, conv, resample, sink, NULL);
    }
    else
    {
        gst_bin_add_many(GST_BIN(pipe), q, conv, sink, NULL);
        gst_element_sync_state_with_parent(q);
        gst_element_sync_state_with_parent(conv);
        gst_element_sync_state_with_parent(sink);
        gst_element_link_many(q, conv, sink, NULL);
    }

    qpad = gst_element_get_static_pad(q, "sink");
    ret = gst_pad_link(pad, qpad);
    g_assert_cmphex(ret, ==, GST_PAD_LINK_OK);
    gst_object_unref(qpad);
}

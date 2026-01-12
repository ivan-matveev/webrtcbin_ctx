// SPDX-FileCopyrightText: 2022 Ivan Matveev <imatveev13@yandex.ru>
// SPDX-License-Identifier: MIT

#include "webrtcbin_ctx.h"
#include "webrtcbin_util.h"
#include "log.h"
#include "magic_enum.hpp"

void on_notify_state(GstElement *webrtcbin, GParamSpec *pspec, gpointer user_data)
{
    auto webrtc = reinterpret_cast<webrtc_ctx_t*>(user_data);
    LOGPP(webrtc->name_
        << ":" << magic_enum::enum_name(::signaling_state(webrtcbin))
        << ":" << magic_enum::enum_name(::ice_connection_state(webrtcbin))
        << ":" << magic_enum::enum_name(::ice_gathering_state(webrtcbin)));
}

int main(int argc, char* argv[])
{
    gst_init(&argc, &argv);
    webrtc_ctx_t webrtc1;
    webrtc_ctx_t webrtc2;
    webrtc1.name_ = "webrtc1";
    webrtc2.name_ = "webrtc2";
//     assert(webrtc1.init({.videosrc="v4l2src "}));
    assert(webrtc1.init({.videosrc="v4l2src ! video/x-raw,width=640,height=480 "}));
    assert(webrtc2.init({.videosrc="videotestsrc is-live=true pattern=ball background-color=0xff0000ff foreground-color=0xffff0000"}));

    g_signal_connect(webrtc1.webrtc_, "notify::signaling-state", G_CALLBACK(on_notify_state), &webrtc1);
    g_signal_connect(webrtc2.webrtc_, "notify::signaling-state", G_CALLBACK(on_notify_state), &webrtc2);

    g_signal_connect(webrtc1.webrtc_, "notify::ice-gathering-state", G_CALLBACK(on_notify_state), &webrtc1);
    g_signal_connect(webrtc2.webrtc_, "notify::ice-gathering-state", G_CALLBACK(on_notify_state), &webrtc2);

    g_signal_connect(webrtc1.webrtc_, "notify::ice-connection-state", G_CALLBACK(on_notify_state), &webrtc1);
    g_signal_connect(webrtc2.webrtc_, "notify::ice-connection-state", G_CALLBACK(on_notify_state), &webrtc2);

    auto thd1 = std::thread(&webrtc_ctx_t::run, &webrtc1);
    auto thd2 = std::thread(&webrtc_ctx_t::run, &webrtc2);

    webrtc1.wait_on_negotiation_needed();
    webrtc2.wait_on_negotiation_needed();

    LOGPP("webrtc1:" << magic_enum::enum_name(webrtc1.signaling_state()));
    LOGPP("webrtc2:" << magic_enum::enum_name(webrtc2.signaling_state()));

    auto offer = webrtc1.create_offer();
    assert(offer);
    webrtc1.set_local_description_(offer);
//     LOGPP("webrtc1:offer->sdp:\n" << gst_sdp_message_as_text(offer->sdp));
    LOGPP("webrtc1:" << magic_enum::enum_name(webrtc1.signaling_state()));
    LOGPP("webrtc2:" << magic_enum::enum_name(webrtc2.signaling_state()));

    webrtc2.set_remote_description_(offer);
//     webrtc2.set_remote_description_offer_(offer->sdp);
    LOGPP("webrtc1:" << magic_enum::enum_name(webrtc1.signaling_state()));
    LOGPP("webrtc2:" << magic_enum::enum_name(webrtc2.signaling_state()));

    auto answer = webrtc2.create_answer();
    assert(answer);
    webrtc2.set_local_description_(answer);
    webrtc1.set_remote_description_(answer);

    LOGPP("webrtc1:" << magic_enum::enum_name(webrtc1.signaling_state()));
    LOGPP("webrtc2:" << magic_enum::enum_name(webrtc2.signaling_state()));

    for (auto const& candidate :webrtc1.ice_candidate_local_list_)
    {
        webrtc2.add_ice_candidate(candidate.sdpmlineindex, candidate.candidate.c_str());
    }
    for (auto const& candidate :webrtc2.ice_candidate_local_list_)
    {
        webrtc1.add_ice_candidate(candidate.sdpmlineindex, candidate.candidate.c_str());
    }
    LOGPP("webrtc1:" << magic_enum::enum_name(webrtc1.signaling_state()));
    LOGPP("webrtc2:" << magic_enum::enum_name(webrtc2.signaling_state()));

    thd1.join();
    thd2.join();
    LOG("");
}

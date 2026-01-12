
.PHONY: clean

PKG_CONFIG_LIB_LIST := \
	gstreamer-1.0 \
	gstreamer-sdp-1.0 \
	gstreamer-webrtc-1.0 \

CFLAGS += -O0 -g -Wall -fno-omit-frame-pointer
CFLAGS += -Wno-unused-function
# CFLAGS += -fsanitize=address
# LDFLAGS += -static-libasan

webrtcbin_ctx_demo: webrtcbin_ctx_demo.cpp webrtcbin_ctx.cpp
	pkg-config --libs --cflags $(PKG_CONFIG_LIB_LIST)
	$(CXX) $(CFLAGS) $^ $(LIBS) -o $@ `pkg-config --libs --cflags $(PKG_CONFIG_LIB_LIST)` \
		$(LDFLAGS)

webrtc1: webrtc1.cpp
	pkg-config --libs --cflags $(PKG_CONFIG_LIB_LIST)
	$(CXX) $(CFLAGS) $^ $(LIBS) -o $@ `pkg-config --libs --cflags $(PKG_CONFIG_LIB_LIST)` \
		$(LDFLAGS)
		
clean:
	$(RM) webrtcbin_ctx_demo

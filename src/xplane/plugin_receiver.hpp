#ifndef ZOAL_ATC_XPLANE_PLUGIN_RECEIVER_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_RECEIVER_HPP

// The thread that reads the console's frames and hands each to its owner.
namespace zoal_atc::xplane::plugin {

void start_reply_receiver();
// Closes the socket and joins the thread, then drops the queued replies.
void stop_reply_receiver();

} // namespace zoal_atc::xplane::plugin

#endif

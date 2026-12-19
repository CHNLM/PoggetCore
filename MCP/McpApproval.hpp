#pragma once
#include <string_view>

namespace PoggetCore::MCP {
// Access grants and automatic confirmations are separate. Selecting a policy
// never grants access or permission to execute programs.
enum class ApprovalCategory { data, write, external };
inline constexpr unsigned AutoWrite = 8U, AutoData = 16U, AutoExternal = 32U, AutoEnabled = 64U;
inline unsigned ApprovalBit(ApprovalCategory category) {
    return category==ApprovalCategory::data?AutoData:category==ApprovalCategory::write?AutoWrite:AutoExternal;
}
inline unsigned AutomaticApprovalFlags(bool enabled,bool data=true,bool write=true,bool external=false) {
    return enabled?AutoEnabled|(data?AutoData:0U)|(write?AutoWrite:0U)|(external?AutoExternal:0U):0U;
}
inline bool HasAutomaticApproval(unsigned flags,ApprovalCategory category) {
    return (flags&AutoEnabled) && (flags&ApprovalBit(category));
}
inline bool CategoryNeedsConfirmation(unsigned flags,ApprovalCategory category) {
    return (flags&AutoEnabled) && !HasAutomaticApproval(flags,category);
}
}

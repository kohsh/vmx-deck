/**
 * @file HostSidebar.cpp
 * @brief The host controls' widgets, laid out top to bottom.
 * @ingroup vmxdeck_client_front_panel_sim
 */

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_front_panel_sim/HostSidebar.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <utility>

namespace vmxdeck::client_front_panel_sim
{

/* ==== Internal Types ====================================================== */

namespace
{

constexpr int kRowH     = 26; ///< A row of buttons.
constexpr int kGap      = 6;  ///< Between widgets.
constexpr int kTextH    = 11; ///< A line of text.
constexpr int kSectionH = 20; ///< A section heading and the space above it.
constexpr int kArrowW   = 26; ///< A previous/next button.
constexpr int kStepPct  = 10; ///< How far one click moves the fault.

/** @brief Adds widgets downwards from the top of the area. */
class Column
{
  public:
    Column(
        PanelRect                   area,
        std::vector<SidebarWidget> &out
    )
    : m_area(area), m_y(area.y), m_out(out)
    {
    }

    void heading(
        const std::string &text
    )
    {
        m_y += kSectionH - kTextH;
        add(SidebarWidgetKind::Text, m_area.x, m_area.w, kTextH, text,
            SidebarTone::Heading);
        m_y += kTextH + kGap;
    }

    /** @brief A line of text, wrapped to the width. */
    void text(
        const std::string &text,
        SidebarTone        tone
    )
    {
        const auto perLine =
            static_cast<size_t>(std::max(1, m_area.w / kSidebarCharW));
        size_t start = 0;
        do
        {
            size_t len = std::min(perLine, text.size() - start);
            if (start + len < text.size())
            {
                const size_t space = text.rfind(' ', start + len);
                if (space != std::string::npos && space > start)
                {
                    len = space - start;
                }
            }
            add(SidebarWidgetKind::Text, m_area.x, m_area.w, kTextH,
                text.substr(start, len), tone);
            m_y   += kTextH;
            start += len;
            while (start < text.size() && text[start] == ' ')
            {
                ++start;
            }
        } while (start < text.size());
        m_y += kGap / 2;
    }

    /** @brief A row of equal buttons. */
    void buttons(
        std::vector<SidebarWidget> row
    )
    {
        const int n = static_cast<int>(row.size());
        const int w = (m_area.w - ((n - 1) * kGap)) / n;
        int       x = m_area.x;
        for (auto &button : row)
        {
            button.kind = SidebarWidgetKind::Button;
            button.rect = PanelRect{.x = x, .y = m_y, .w = w, .h = kRowH};
            m_out.push_back(std::move(button));
            x += w + kGap;
        }
        m_y += kRowH + kGap;
    }

    /** @brief `[<] value [>]`, with a label in front. */
    void chooser(
        const std::string &label,
        const std::string &value,
        SidebarAction      previous,
        SidebarAction      next,
        bool               bEnabled
    )
    {
        const int labelW = 7 * kSidebarCharW;
        add(SidebarWidgetKind::Text, m_area.x, labelW, kRowH, label,
            SidebarTone::Dim);
        const int left  = m_area.x + labelW;
        const int right = m_area.x + m_area.w - kArrowW;
        button(left, kArrowW, "<", previous, bEnabled);
        add(SidebarWidgetKind::Text, left + kArrowW + kGap,
            right - left - kArrowW - (2 * kGap), kRowH, value,
            bEnabled ? SidebarTone::Plain : SidebarTone::Dim);
        button(right, kArrowW, ">", next, bEnabled);
        m_y += kRowH + kGap;
    }

    void bar(
        int                percent,
        const std::string &label
    )
    {
        SidebarWidget w;
        w.kind = SidebarWidgetKind::ProgressBar;
        w.rect = PanelRect{.x = m_area.x, .y = m_y, .w = m_area.w, .h = kRowH};
        w.text = label;
        w.percent = percent;
        m_out.push_back(std::move(w));
        m_y += kRowH + kGap;
    }

  private:
    void add(
        SidebarWidgetKind  kind,
        int                x,
        int                w,
        int                h,
        const std::string &text,
        SidebarTone        tone
    )
    {
        SidebarWidget widget;
        widget.kind = kind;
        widget.rect = PanelRect{.x = x, .y = m_y, .w = w, .h = h};
        widget.text = text;
        widget.tone = tone;
        m_out.push_back(std::move(widget));
    }

    void button(
        int                x,
        int                w,
        const std::string &text,
        SidebarAction      action,
        bool               bEnabled
    )
    {
        SidebarWidget widget;
        widget.kind     = SidebarWidgetKind::Button;
        widget.rect     = PanelRect{.x = x, .y = m_y, .w = w, .h = kRowH};
        widget.text     = text;
        widget.action   = action;
        widget.bEnabled = bEnabled;
        m_out.push_back(std::move(widget));
    }

    PanelRect                   m_area;
    int                         m_y;
    std::vector<SidebarWidget> &m_out;
};

SidebarWidget
makeButton
(
    const char   *pText,
    SidebarAction action,
    bool          bEnabled,
    bool          bLatched = false
)
{
    SidebarWidget w;
    w.text     = pText;
    w.action   = action;
    w.bEnabled = bEnabled;
    w.bLatched = bLatched;
    return w;
}

std::string
usbStatusText
(
    const UsbHostState &usb
)
{
    if (!usb.bConnected)
    {
        return "NO USB HOST (RUN THE DECK ON USB-C)";
    }
    std::string text  = usb.bConfigured ? "ENUMERATED" : "NOT ENUMERATED";
    text             += usb.bDtr ? "  PORT OPEN" : "  PORT CLOSED";
    if (usb.bSuspended)
    {
        text += "  ASLEEP";
    }
    return text;
}

} // namespace

/* ==== Public Function Implementations ===================================== */

SidebarAction
sidebarActionFromName
(
    std::string_view name
)
{
    struct Named
    {
        std::string_view name;
        SidebarAction    action;
    };
    static constexpr Named kNames[] = {
        {.name = "sleep", .action = SidebarAction::ToggleSleep},
        {.name = "open", .action = SidebarAction::OpenPort},
        {.name = "close", .action = SidebarAction::ClosePort},
        {.name = "touch", .action = SidebarAction::Touch},
        {.name = "reset", .action = SidebarAction::Reset},
        {.name = "reset-vol", .action = SidebarAction::ResetHoldingKnob},
        {.name = "power-cycle", .action = SidebarAction::PowerCycle},
        {.name = "info", .action = SidebarAction::ReadInfo},
        {.name = "start-app", .action = SidebarAction::RebootToApp},
        {.name = "stay", .action = SidebarAction::StayInBootloader},
        {.name = "prev-image", .action = SidebarAction::PreviousPackage},
        {.name = "next-image", .action = SidebarAction::NextPackage},
        {.name = "prev-fault", .action = SidebarAction::PreviousFault},
        {.name = "next-fault", .action = SidebarAction::NextFault},
        {.name = "earlier", .action = SidebarAction::EarlierFault},
        {.name = "later", .action = SidebarAction::LaterFault},
        {.name = "host-checks", .action = SidebarAction::ToggleHostChecks},
        {.name = "update", .action = SidebarAction::StartUpdate},
    };
    for (const Named &n : kNames)
    {
        if (n.name == name)
        {
            return n.action;
        }
    }
    return SidebarAction::None;
}

HostSidebar::HostSidebar
(
    PanelRect                area,
    std::vector<std::string> packageNames
)
: m_area(area), m_packages(std::move(packageNames))
{
}

std::vector<SidebarWidget>
HostSidebar::widgets
(
    const UsbHostState &usb,
    const BenchState   &bench
) const
{
    std::vector<SidebarWidget> out;
    Column                     col(m_area, out);
    const bool                 bHost = usb.bConnected;
    const bool                 bIdle = bHost && !bench.bBusy;

    col.heading("COMPUTER");
    col.buttons(
        {
            makeButton(
                usb.bSuspended ? "WAKE" : "SLEEP", SidebarAction::ToggleSleep,
                bHost, usb.bSuspended
            ),
            makeButton("OPEN PORT", SidebarAction::OpenPort, bHost),
            makeButton("CLOSE PORT", SidebarAction::ClosePort, bHost),
        }
    );
    col.text(
        usbStatusText(usb), bHost ? SidebarTone::Plain : SidebarTone::Warn
    );

    col.heading("BOARD");
    col.buttons(
        {
            makeButton("RESET", SidebarAction::Reset, bHost),
            makeButton("RESET+VOL", SidebarAction::ResetHoldingKnob, bHost),
            makeButton("POWER CYCLE", SidebarAction::PowerCycle, bHost),
        }
    );

    col.heading("BOOTLOADER");
    col.buttons(
        {
            makeButton("1200 TOUCH", SidebarAction::Touch, bHost),
            makeButton("READ INFO", SidebarAction::ReadInfo, bIdle),
        }
    );
    col.buttons(
        {
            makeButton("START APP", SidebarAction::RebootToApp, bIdle),
            makeButton(
                "STAY IN BOOTLOADER", SidebarAction::StayInBootloader, bIdle
            ),
        }
    );
    if (bench.info.empty())
    {
        col.text("NO INFO YET: READ INFO", SidebarTone::Dim);
    }
    for (const std::string &line : bench.info)
    {
        col.text(line, SidebarTone::Plain);
    }

    col.heading("UPDATE");
    const bool bPackages = !m_packages.empty();
    col.chooser(
        "IMAGE",
        bPackages ? m_packages[static_cast<size_t>(m_package)] : "NONE FOUND",
        SidebarAction::PreviousPackage, SidebarAction::NextPackage,
        bPackages && m_packages.size() > 1U
    );
    col.chooser(
        "FAULT", updateFaultLabel(m_plan.fault), SidebarAction::PreviousFault,
        SidebarAction::NextFault, true
    );
    const bool bFault = m_plan.fault != UpdateFault::None;
    col.chooser(
        "AT", bFault ? std::to_string(m_plan.atPercent) + "% WRITTEN" : "-",
        SidebarAction::EarlierFault, SidebarAction::LaterFault, bFault
    );
    col.chooser(
        "CHECKS", m_plan.bSkipHostChecks ? "DECK ONLY" : "COMPUTER, THEN DECK",
        SidebarAction::ToggleHostChecks, SidebarAction::ToggleHostChecks, true
    );
    col.buttons(
        {
            makeButton(
                "START UPDATE", SidebarAction::StartUpdate, bIdle && bPackages
            ),
        }
    );
    const bool bUpdating = bench.bBusy && bench.job == "UPDATE";
    col.bar(
        bUpdating ? bench.percent : -1, bUpdating ? bench.stage : std::string()
    );
    if (!bench.result.empty() && !bench.bBusy)
    {
        col.text(
            bench.job + ": " + bench.result,
            bench.bResultOk ? SidebarTone::Good : SidebarTone::Bad
        );
    }
    else if (bench.bBusy)
    {
        col.text(bench.job + "...", SidebarTone::Dim);
    }
    return out;
}

SidebarAction
HostSidebar::actionAt
(
    const std::vector<SidebarWidget> &widgets,
    int                               x,
    int                               y
)
{
    for (const SidebarWidget &w : widgets)
    {
        if (w.kind == SidebarWidgetKind::Button && w.bEnabled &&
            x >= w.rect.x && x < w.rect.x + w.rect.w && y >= w.rect.y &&
            y < w.rect.y + w.rect.h)
        {
            return w.action;
        }
    }
    return SidebarAction::None;
}

bool
HostSidebar::choose
(
    SidebarAction action
)
{
    const int packages = static_cast<int>(m_packages.size());
    const int faults   = kUpdateFaultCount;
    const int fault    = static_cast<int>(m_plan.fault);
    switch (action)
    {
        case SidebarAction::PreviousPackage:
            m_package =
                (packages > 0) ? (m_package + packages - 1) % packages : 0;
            return true;
        case SidebarAction::NextPackage:
            m_package = (packages > 0) ? (m_package + 1) % packages : 0;
            return true;
        case SidebarAction::PreviousFault:
            m_plan.fault =
                static_cast<UpdateFault>((fault + faults - 1) % faults);
            return true;
        case SidebarAction::NextFault:
            m_plan.fault = static_cast<UpdateFault>((fault + 1) % faults);
            return true;
        case SidebarAction::EarlierFault:
            m_plan.atPercent = std::max(0, m_plan.atPercent - kStepPct);
            return true;
        case SidebarAction::LaterFault:
            m_plan.atPercent = std::min(100, m_plan.atPercent + kStepPct);
            return true;
        case SidebarAction::ToggleHostChecks:
            m_plan.bSkipHostChecks = !m_plan.bSkipHostChecks;
            return true;
        default: return false;
    }
}

int
HostSidebar::packageIndex() const
{
    return m_packages.empty() ? -1 : m_package;
}

FaultPlan
HostSidebar::faultPlan() const
{
    return m_plan;
}

} // namespace vmxdeck::client_front_panel_sim

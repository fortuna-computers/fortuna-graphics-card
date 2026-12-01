#include "monitor.h"

#include "config/config.h"
#include "output/aspect.h"

#include <stdio.h>

static struct {
    bool known;              // EDID read
    MonitorId id;
    char name[14];
    OutputAspect automatic;  // Auto's choice
    OutputAspect no_edid;    // the settings area's aspect ratio
} monitor;

static const char *aspect_text(OutputAspect a)
{
    return a == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3";
}

static void identify(void)
{
    uint8_t raw[EDID_SIZE];
    monitor.known = false;
    monitor.automatic = OUTPUT_ASPECT_4_3;
    if (!output_edid(raw))
        return;
    Edid edid;
    edid_parse(raw, &edid);
    monitor.known = true;
    snprintf(monitor.id.maker, sizeof monitor.id.maker, "%s", edid.maker);
    monitor.id.product = edid.product;
    snprintf(monitor.name, sizeof monitor.name, "%s", edid.name);
    if (!output_aspect_from_edid(&edid, &monitor.automatic))
        monitor.automatic = OUTPUT_ASPECT_4_3;
}

void monitor_power_on_aspect(TerminalSettings *s)
{
    identify();
    monitor.no_edid = s->aspect;
    s->aspect_auto = false;
    if (!monitor.known) {
        printf("terminal: no EDID, aspect ratio %s (setup menu)\n", aspect_text(s->aspect));
        return;
    }
    if (config_monitor_aspect(&monitor.id, &s->aspect)) {
        printf("terminal: monitor %s %04X \"%s\": aspect ratio %s (saved for it)\n",
               monitor.id.maker, monitor.id.product, monitor.name, aspect_text(s->aspect));
    } else {
        s->aspect = monitor.automatic;
        s->aspect_auto = true;
        printf("terminal: monitor %s %04X \"%s\": aspect ratio %s (Auto, from EDID)\n",
               monitor.id.maker, monitor.id.product, monitor.name, aspect_text(s->aspect));
    }
}

OutputAspect monitor_auto_aspect(void)
{
    return monitor.automatic;
}

TerminalSettings monitor_save_choice(const TerminalSettings *s)
{
    TerminalSettings stored = *s;
    if (monitor.known) {
        config_save_monitor_aspect(&monitor.id, s->aspect_auto, s->aspect);
        stored.aspect = monitor.no_edid;
    } else {
        monitor.no_edid = s->aspect;
    }
    stored.aspect_auto = false;
    return stored;
}

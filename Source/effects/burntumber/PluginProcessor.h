#pragma once
#include "common/Processor.h"
#include "UmberDsp.h"

class BurntUmberProcessor final : public burntumberpedal::ProcessorFor<umber::Circuit>
{
public:
    BurntUmberProcessor();
};

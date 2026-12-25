#pragma once
#include "common/Processor.h"
#include "UsherDsp.h"

class TheUsherProcessor final : public theusherpedal::ProcessorFor<usher::Circuit>
{
public:
    TheUsherProcessor();
};

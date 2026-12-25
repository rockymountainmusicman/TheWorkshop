#pragma once
#include "common/Processor.h"
#include "UlyssesDsp.h"

class TheUlyssesProcessor final : public theulyssespedal::ProcessorFor<ulysses::Circuit>
{
public:
    TheUlyssesProcessor();
};

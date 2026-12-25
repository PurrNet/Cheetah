#pragma once

/** What AStopper does, which a test says (PurrSessionTest.cpp). */
namespace PurrStops
{
	extern int32 Opens; // As its level begins, others in on this port. 0: nothing
	void Stop(bool bAgain);
}

#include "Wrong.h"

void ABase::Think() { Rest(); }

void ABase::Rest() { Count++; }

void AWrong::Step() { Machine.Run(this); }

void AWrong::Marked() { Steps++; }

void AWrong::Walk() { Steps++; }

void AWrong::Takes(int32 By) { Steps += By; }

int32 AWrong::Gives() { return Steps; }

void AWrong::Turn() { Steps--; }

void AWrong::Machine_Run() { Steps = 0; }

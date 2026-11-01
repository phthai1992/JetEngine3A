#include "TestFramework.h"
#include "NativeInputBuffer.h"
#include "InputSampleAssembler.h"
using namespace JetEngine::Launcher::Private;
using Button=JetEngine::Application::InputButton;
using Kind=JetEngine::Application::InputEventKind;

JET_TEST("Native transport keeps short edges without changing the epoch baseline"){
    NativeInputBuffer buffer;buffer.Begin(true,true);
    InputSampleAssembler assembler;(void)assembler.Assemble(buffer.Drain());
    buffer.Button(Button::W,true);buffer.Button(Button::W,true);buffer.Button(Button::W,false);
    const auto batch=buffer.Drain();JET_CHECK(batch.count==2&&batch.baselineHeld==0);
    const auto sample=assembler.Assemble(batch);
    JET_CHECK(sample.WasPressed(Button::W)&&sample.WasReleased(Button::W)&&!sample.IsDown(Button::W));
    JET_CHECK(buffer.Drain().count==0);
}
JET_TEST("Native transport ten contacts retain IDs across reorder and reject the eleventh"){
    NativeInputBuffer buffer;buffer.Begin(true);
    for(int id=0;id<10;++id)buffer.Contact(Kind::ContactDown,id,float(id),0,100);
    const auto downs=buffer.Drain();JET_CHECK(downs.count==10);
    for(int id=9;id>=0;--id)buffer.Contact(Kind::ContactMove,id,20,0,200);
    const auto moves=buffer.Drain();JET_CHECK(moves.count==10);
    for(std::size_t i=0;i<10;++i)JET_CHECK(downs.values[i].contactKey==moves.values[9-i].contactKey);
    buffer.Contact(Kind::ContactDown,11,0,0,300);
    JET_CHECK(buffer.Drain().lost&&buffer.LossCount()==1);
}
JET_TEST("Native transport cancel and contact reuse issue distinct activations"){
    NativeInputBuffer buffer;buffer.Begin(true);
    buffer.Contact(Kind::ContactDown,7,1,2,10);const auto first=buffer.Drain();
    buffer.CancelContacts(20);auto cancel=buffer.Drain();
    JET_CHECK(cancel.count==1&&cancel.values[0].kind==Kind::ContactCancel);
    buffer.Contact(Kind::ContactDown,7,800,900,30);const auto second=buffer.Drain();
    JET_CHECK(second.count==1&&second.values[0].contactKey!=first.values[0].contactKey);
}
JET_TEST("Native transport overflow discards the whole batch and recovers neutrally"){
    NativeInputBuffer buffer;buffer.Begin(true);
    for(int i=0;i<257;++i)buffer.Pointer(float(i),0);
    const auto lost=buffer.Drain();JET_CHECK(lost.lost&&lost.count==0);
    buffer.Begin(true);buffer.Contact(Kind::ContactMove,5,0,0,1);buffer.Button(Button::W,false);
    JET_CHECK(buffer.Drain().count==0);
    buffer.Button(Button::W,true);JET_CHECK(buffer.Drain().count==1);
}
JET_TEST("Native focus baseline adopts held keys without phantom presses and drops background input"){
    NativeInputBuffer buffer;InputSampleAssembler assembler;buffer.Begin(true,true);
    (void)assembler.Assemble(buffer.Drain());buffer.Button(Button::W,true);(void)assembler.Assemble(buffer.Drain());
    buffer.Begin(false);buffer.Button(Button::W,false);
    const auto lost=assembler.Assemble(buffer.Drain());JET_CHECK(lost.WasReleased(Button::W)&&lost.down==0);
    buffer.Begin(true,true,JetEngine::Application::ToInputButtonMask(Button::A));
    const auto restored=assembler.Assemble(buffer.Drain());JET_CHECK(restored.IsDown(Button::A)&&restored.pressed==0);
    buffer.Begin(false);(void)assembler.Assemble(buffer.Drain());buffer.Begin(true);
    buffer.Contact(Kind::ContactMove,3,200,200,50);JET_CHECK(assembler.Assemble(buffer.Drain()).contactCount==0);
}
JET_TEST("Native transport regressive timestamps invalidate incomplete history"){
    NativeInputBuffer buffer;buffer.Begin(true);buffer.Button(Button::W,true,200);buffer.Button(Button::W,false,100);
    const auto batch=buffer.Drain();JET_CHECK(batch.lost&&batch.count==0);
}
JET_TEST("Native queued events predating session attachment or interruption cannot activate new state"){
    NativeInputBuffer buffer;buffer.Begin(true);buffer.DiscardSourceBefore(100);
    buffer.Button(Button::W,true,99);buffer.Contact(Kind::ContactDown,7,10,20,99);
    JET_CHECK(buffer.Drain().count==0);
    buffer.Button(Button::W,true,101);buffer.Contact(Kind::ContactDown,7,30,40,101);
    auto fresh=buffer.Drain();JET_CHECK(fresh.count==2&&fresh.values[1].kind==Kind::ContactDown);
    buffer.Begin(false);buffer.DiscardSourceBefore(200);buffer.Begin(true);
    buffer.Contact(Kind::ContactDown,9,0,0,150);JET_CHECK(buffer.Drain().count==0);
    buffer.Contact(Kind::ContactDown,9,0,0,201);JET_CHECK(buffer.Drain().count==1);
}

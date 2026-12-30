#include "display_panel.hpp"
#include "display_bus_codec.hpp"
#include <cassert>
#include <iostream>
using namespace amir::boot_hub;
int main() {
  assert(composeDisplayId(0x81,0x81,0xB3)==0x8181B3);
  assert(composeDisplayId(0x85,0x85,0x52)==0x858552);
  assert(composeDisplayId(0x00,0x93,0x07)==0x009307);
  assert(parallelDataPinLevel(0x01,0)==1 && parallelDataPinLevel(0x01,7)==0);
  assert(parallelDataPinLevel(0x80,0)==0 && parallelDataPinLevel(0x80,7)==1);
  assert(parallelDataPinsToByte(0x01)==0x80);
  assert(parallelDataPinsToByte(0x80)==0x01);
  assert(parallelDataPinsToByte(0x96)==0x69);
  assert(parallelDataPinsToByte(0xA5)==0xA5);
  const auto original=detectDisplayPanel(0x8181B3);
  assert(original.controller==DisplayController::St7789 && original.known_id);
  assert(!original.high_gamma && !original.mirrored_variant);
  const auto high_gamma=detectDisplayPanel(0xFF858552);
  assert(high_gamma.controller==DisplayController::St7789 && high_gamma.known_id && high_gamma.high_gamma);
  const auto mirrored=detectDisplayPanel(0x009307);
  assert(mirrored.controller==DisplayController::Gc9307 && mirrored.known_id && mirrored.mirrored_variant);
  const auto unknown=detectDisplayPanel(0);
  assert(unknown.controller==DisplayController::St7789 && !unknown.known_id);
  const auto st=panelInitSequence(original);
  assert(st.count==15 && st.commands[0].command==0x11 && st.commands[0].delay_ms==120);
  assert(st.commands[2].command==0xB2 && st.commands[2].payload_size==5);
  assert(st.commands[12].command==0xE0 && st.commands[12].payload_size==14);
  assert(st.commands[12].payload[0]==0xF0 && st.commands[12].payload[13]==0x32);
  assert(st.commands[14].command==0x29 && st.commands[14].delay_ms==120);
  const auto gamma=panelInitSequence(high_gamma);
  assert(gamma.count==17);
  assert(gamma.commands[15].command==0x26 && gamma.commands[15].payload[0]==0x08);
  assert(gamma.commands[16].command==0x55 && gamma.commands[16].payload[0]==0xB1);
  const auto gc=panelInitSequence(mirrored);
  assert(gc.count==32 && gc.commands[0].command==0xFE);
  assert(gc.commands[19].command==0xF0 && gc.commands[19].payload_size==6);
  assert(gc.commands[30].command==0x11 && gc.commands[30].delay_ms==200);
  assert(gc.commands[31].command==0x29);
  std::cout<<"BOOT HUB display panel detection, bus codec and init table tests passed\n";
}

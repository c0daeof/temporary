#ifndef NEURALWORLD_NEURAL_IO_H
#define NEURALWORLD_NEURAL_IO_H

#include "neuralworld/controller.h"
#include "neuralworld/neural_network.h"
#include "neuralworld/sensors.h"

namespace nw {

void encode_sensors(const Sensors& sensors, NeuralInputs& out) noexcept;
ActionCommand decode_action(const NeuralOutputs& outputs) noexcept;

} // namespace nw

#endif // NEURALWORLD_NEURAL_IO_H

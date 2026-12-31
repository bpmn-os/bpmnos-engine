#ifndef BPMNOS_Execution_DeferralDecision_H
#define BPMNOS_Execution_DeferralDecision_H

#include <bpmn++.h>
#include "execution/controller/src/Decision.h"

namespace BPMNOS::Execution {

/**
 * @brief Represents the decision not to act for a token until its decision situation has changed.
 *
 * The token is the one representing the decision point: the performer token for the entries of sequential activities,
 * and the token awaiting the decision otherwise. The decision leaves the state of the token unchanged. It is recorded
 * by the @ref Deferrals observing it, which withhold the decisions of the token until a reconsideration.
 */
struct DeferralDecision : Decision {
  /// Defers the decision point of the token of the request, one of the requests pending there.
  DeferralDecision(const DecisionRequest* request, Evaluator* evaluator);
  void processBy(Engine* engine) const override;
  std::shared_ptr<Evaluation> evaluate() override;

  nlohmann::ordered_json jsonify() const override;
};

} // namespace BPMNOS::Execution

#endif // BPMNOS_Execution_DeferralDecision_H

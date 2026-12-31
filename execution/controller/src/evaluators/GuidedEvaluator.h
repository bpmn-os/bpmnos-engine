#ifndef BPMNOS_Execution_GuidedEvaluator_H
#define BPMNOS_Execution_GuidedEvaluator_H

#include <bpmn++.h>
#include "LocalEvaluator.h"

namespace BPMNOS::Execution {

/**
 * @brief Class using the guidance that may be provided to determine the reward of a decision.
 */
class GuidedEvaluator : public LocalEvaluator {
public:
  bool updateValues(EntryDecision* decision, Status& status, Data& data) override;
  bool updateValues(ChoiceDecision* decision, Status& status, Data& data) override;
  bool updateValues(MessageDeliveryDecision* decision, Status& status, Data& data) override;

  std::shared_ptr<Evaluation> evaluate(EntryDecision* decision) override;
  std::shared_ptr<Evaluation> evaluate(ChoiceDecision* decision) override;
  std::shared_ptr<Evaluation> evaluate(MessageDeliveryDecision* decision) override;
  /// Returns the value of the deferral stated by the guidance, null if its condition does not hold or its value is undefined.
  std::shared_ptr<Evaluation> evaluate(DeferralDecision* decision) override;

  std::set<const BPMNOS::Model::Attribute*> getDependencies(EntryDecision* decision) override;
  std::set<const BPMNOS::Model::Attribute*> getDependencies(ChoiceDecision* decision) override;
  std::set<const BPMNOS::Model::Attribute*> getDependencies(MessageDeliveryDecision* decision) override;

};

} // namespace BPMNOS::Execution

#endif // BPMNOS_Execution_GuidedEvaluator_H

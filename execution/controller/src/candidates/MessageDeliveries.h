#ifndef BPMNOS_Execution_MessageDeliveries_H
#define BPMNOS_Execution_MessageDeliveries_H

#include <bpmn++.h>
#include "execution/engine/src/Message.h"
#include "execution/engine/src/MessageDeliveryRequest.h"
#include "execution/controller/src/CachedCandidates.h"
#include "execution/controller/src/Evaluator.h"
#include "execution/controller/src/decisions/MessageDeliveryDecision.h"

namespace BPMNOS::Execution {

/**
 * @brief Message delivery decision candidates, ranked by reward.
 *
 * A message delivery request can be fulfilled by a created @ref Message whose origin is an admissible
 * sender and whose header matches the recipient header. notice collects the matching request/message
 * pairs; evaluateCandidates evaluates each (after updating the recipient's status with the message), so
 * the front of the reward-ordered set is the best feasible delivery (best-of-all, compared by the controller with the best of the other collections).
 */
class MessageDeliveries : public CachedCandidates< std::weak_ptr<const Token>, std::weak_ptr<const DecisionRequest>, std::weak_ptr<const Message> > {
public:
  static constexpr Observable::Type requestType = Observable::Type::MessageDeliveryRequest; ///< The type of the requests the candidates respond to
  MessageDeliveries(std::shared_ptr<Evaluator> evaluator);
  /// The candidates of tokens deferred by the given deferrals are neither evaluated nor yielded while deferred.
  MessageDeliveries(std::shared_ptr<Evaluator> evaluator, const Deferrals& deferrals);
  void connect(Notifier* notifier) override;
  void notice(const Observable* observable) override;
  void clear() override;
protected:
  void evaluateCandidates() override;
private:
  /// Requests awaiting a delivery. The header a request is matched by is the request's own.
  auto_list< std::weak_ptr<const Token>, std::weak_ptr<const MessageDeliveryRequest> > requests;
  auto_list< std::weak_ptr<const Message> > messages;
};

} // namespace BPMNOS::Execution

#endif // BPMNOS_Execution_MessageDeliveries_H

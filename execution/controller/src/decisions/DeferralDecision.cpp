#include "DeferralDecision.h"
#include "execution/engine/src/DecisionRequest.h"
#include "execution/engine/src/StateMachine.h"
#include "execution/controller/src/Deferrals.h"
#include "execution/controller/src/Evaluator.h"

using namespace BPMNOS::Execution;

DeferralDecision::DeferralDecision(const DecisionRequest* request, Evaluator* evaluator)
  : Event(Deferrals::decisionPoint(request->token))
  , Decision(request, evaluator)
{
}

void DeferralDecision::processBy([[maybe_unused]] Engine* engine) const {
  // not acting changes nothing in the system state
}

std::shared_ptr<Evaluation> DeferralDecision::evaluate() {
  evaluation = evaluator->evaluate(this);
  return evaluation;
}

nlohmann::ordered_json DeferralDecision::jsonify() const {
  nlohmann::ordered_json jsonObject;

  jsonObject["decision"] = "deferral";
  auto token = this->token.lock();
  if ( !token || expired() ) {
    jsonObject["expired"] = true;
    return jsonObject;
  }
  // a performer token at a process belongs to the global state machine, which has no process
  jsonObject["processId"] = ( token->owner->root ? token->owner->root->scope : token->node )->id;
  jsonObject["instanceId"] = BPMNOS::to_string(token->getInstanceId(),STRING);
  jsonObject["nodeId"] = token->node->id;

  if ( reward().has_value() ) {
    jsonObject["reward"] = (double)reward().value();
  }

  return jsonObject;
}

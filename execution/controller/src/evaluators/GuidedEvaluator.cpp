#include "GuidedEvaluator.h"
#include "model/bpmnos/src/DecisionTask.h"
#include "execution/engine/src/SystemState.h"
#include "execution/engine/src/StateMachine.h"
#include "execution/engine/src/Token.h"
#include "execution/data/src/DataProvider.h"
#include "execution/data/src/Scenario.h"
#include "execution/controller/src/Deferrals.h"
#include <limits>

using namespace BPMNOS::Execution;


bool GuidedEvaluator::updateValues(EntryDecision* decision, Status& status, Data& data) {
  auto token = decision->token.lock();
  assert( token );
  if ( !LocalEvaluator::updateValues(decision,status,data) ) {
//std::cerr << "GuidedEvaluator: infeasible entry " << token->node->id << std::endl;
    return false;
  }
  
  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);
  if ( !extensionElements->entryGuidance ) {
//std::cerr << "GuidedEvaluator: No entry guidance" << std::endl;
    return true;
  }

  // apply guidance
  auto guidance = extensionElements->entryGuidance.value().get();
  guidance->apply(status, data, *token->owner->systemState->scenario->dataProvider);
//std::cerr << "GuidedEvaluator: guidance " << guidance->restrictionsSatisfied(token->node,status,data) << ": " << token->node->id << std::endl;

  return guidance->restrictionsSatisfied(status,data);
}

bool GuidedEvaluator::updateValues(ChoiceDecision* decision, Status& status, Data& data) {
  auto token = decision->token.lock();
  assert( token );
  if ( !LocalEvaluator::updateValues(decision,status,data) ) {
    return false;
  }

  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);
  if ( !extensionElements->choiceGuidance ) {
    return true;
  }

  // apply guidance
  auto guidance = extensionElements->choiceGuidance.value().get();
  guidance->apply(status, data, *token->owner->systemState->scenario->dataProvider);

  return guidance->restrictionsSatisfied(status,data);
}


bool GuidedEvaluator::updateValues(MessageDeliveryDecision* decision, Status& status, Data& data) {
  auto token = decision->token.lock();
  assert( token );
  if ( !LocalEvaluator::updateValues(decision,status,data) ) {
    return false;
  }

  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);
  if ( !extensionElements->messageDeliveryGuidance ) {
    return true;
  }

  // apply guidance
  auto guidance = extensionElements->messageDeliveryGuidance.value().get();
  guidance->apply(status, data, *token->owner->systemState->scenario->dataProvider);

  return guidance->restrictionsSatisfied(status,data);
}

std::shared_ptr<Evaluation> GuidedEvaluator::evaluate(EntryDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  assert( token->ready() );
  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);
  Status status = token->status;
  status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = token->owner->systemState->getTime();
  Data data(*token->data);
  double evaluation = (double)extensionElements->getObjective(status,data);
//std::cerr << "Decision: " << decision->jsonify() << std::endl;
//std::cerr << "Token: " << token->jsonify() << std::endl;
//std::cerr << "Initial evaluation: " << evaluation << std::endl;

  bool feasible = updateValues(decision,status,data);
  if ( !feasible ) {
    return nullptr;
  }
//std::cerr << "GuidedEvaluator: unguided evaluation " << extensionElements->getObjective(status,data) << std::endl;

  if ( !extensionElements->entryGuidance ) {
    return std::make_shared<Evaluation>(extensionElements->getObjective(status,data) - evaluation);
  }
  // return evaluation of entry
//std::cerr << "GuidedEvaluator: guided evaluation " << extensionElements->entryGuidance.value()->getObjective(status,data) << std::endl;
  return std::make_shared<Evaluation>(extensionElements->entryGuidance.value()->getObjective(status,data) - evaluation);
}

std::shared_ptr<Evaluation> GuidedEvaluator::evaluate(ChoiceDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  assert( token->busy() );
  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);
  auto evaluation = (double)extensionElements->getObjective(token->status, *token->data);

  assert( dynamic_cast<const ChoiceEvent*>(decision) );
  Status status(token->status);
  status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = token->owner->systemState->getTime();
  Data data(*token->data);
  // apply choices
  for (size_t i = 0; i < extensionElements->choices.size(); i++) {
    extensionElements->attributeRegistry.setValue( extensionElements->choices[i]->attribute, status, data, decision->choices[i] );
  }

  bool feasible = updateValues(decision,status,data);
  if ( !feasible ) {
    return nullptr;
  }

  if ( !extensionElements->choiceGuidance ) {
    return std::make_shared<Evaluation>(extensionElements->getObjective(status,data) - evaluation);
  }

  return std::make_shared<Evaluation>(extensionElements->choiceGuidance.value()->getObjective(status,data) - evaluation);
}

std::shared_ptr<Evaluation> GuidedEvaluator::evaluate(MessageDeliveryDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  assert( token->busy() );

  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);
  Status status = token->status;
  status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = token->owner->systemState->getTime();
  Data data(*token->data);
  double evaluation = (double)extensionElements->getObjective(status,data);
//std::cerr << "Decision: " << decision->jsonify() << std::endl;
//std::cerr << "Token: " << token->jsonify() << std::endl;
//std::cerr << "Initial evaluation:\n" << evaluation << std::endl;

  bool feasible = updateValues(decision,status,data);
  if ( !feasible ) {
//std::cerr << "Infeasible:\n" << decision << decision->jsonify() <<"\n";
    return nullptr;
  }
//std::cerr << "Feasible:\n" << decision << decision->jsonify() <<"\n";
//std::cerr << "Local evaluation:\n" << extensionElements->getObjective(status,data) << std::endl;

  if ( !extensionElements->messageDeliveryGuidance ) {
    return std::make_shared<Evaluation>(extensionElements->getObjective(status,data) - evaluation);
  }
//std::cerr << "Guided evaluation:\n" << extensionElements->messageDeliveryGuidance.value()->getObjective(status,data) << std::endl;
  return std::make_shared<Evaluation>(extensionElements->messageDeliveryGuidance.value()->getObjective(status,data) - evaluation);
}

std::shared_ptr<Evaluation> GuidedEvaluator::evaluate(DeferralDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  auto deferral = Deferrals::deferralOf(token.get());
  if ( !deferral || !deferral->conditionHolds(token->status, *token->data) ) {
    return nullptr;
  }
  auto value = deferral->evaluate(token->status, *token->data);
  if ( value <= -std::numeric_limits<double>::infinity() ) {
    // the value of the stated evaluation is undefined
    return nullptr;
  }
  return std::make_shared<Evaluation>(value);
}


std::set<const BPMNOS::Model::Attribute*> GuidedEvaluator::getDependencies(EntryDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);

  std::set<const BPMNOS::Model::Attribute*> dependencies = LocalEvaluator::getDependencies(decision);
  // add guidance dependencies
  if ( extensionElements->entryGuidance.has_value() ) {
    dependencies.insert(extensionElements->entryGuidance.value()->dependencies.begin(), extensionElements->entryGuidance.value()->dependencies.end());
  }

  return dependencies;
}

std::set<const BPMNOS::Model::Attribute*> GuidedEvaluator::getDependencies(ChoiceDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);

  std::set<const BPMNOS::Model::Attribute*> dependencies = LocalEvaluator::getDependencies(decision);
  // add guidance dependencies
  if ( extensionElements->choiceGuidance.has_value() ) {
    dependencies.insert(extensionElements->choiceGuidance.value()->dependencies.begin(), extensionElements->choiceGuidance.value()->dependencies.end());
  }

  return dependencies;
}

std::set<const BPMNOS::Model::Attribute*> GuidedEvaluator::getDependencies(MessageDeliveryDecision* decision) {
  auto token = decision->token.lock();
  assert( token );
  auto extensionElements = token->node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert(extensionElements);

  std::set<const BPMNOS::Model::Attribute*> dependencies = LocalEvaluator::getDependencies(decision);
  // add guidance dependencies
  if ( extensionElements->messageDeliveryGuidance.has_value() ) {
//std::cerr << "Dependencies: "  << extensionElements->messageDeliveryGuidance.value()->dependencies.size() << "\n";
/*
std::cerr << "All dependencies for " << token->node->id << ": ";
for (const auto* attr : dependencies) std::cerr << attr->name << " ";
std::cerr << std::endl;
*/
    dependencies.insert(extensionElements->messageDeliveryGuidance.value()->dependencies.begin(), extensionElements->messageDeliveryGuidance.value()->dependencies.end());
  }

  return dependencies;
}


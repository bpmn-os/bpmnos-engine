#ifndef BPMNOS_Execution_GreedyDispatcher_H
#define BPMNOS_Execution_GreedyDispatcher_H

#include <bpmn++.h>
#include <memory>
#include <tuple>
#include <limits>
#include <utility>
#include <concepts>
#include <type_traits>
#include <unordered_set>
#include "execution/engine/src/EventDispatcher.h"
#include "Deferrals.h"
#include "Evaluator.h"

namespace BPMNOS::Execution {

struct Mediator;

/// A candidate element: a tuple-like value whose first component is the reward, whose third component is the weak
/// decision request and whose second-to-last component is the decision's weak Event — the only parts a dispatcher reads.
template <typename T>
concept CandidateElement = requires (T candidate) {
  { std::get<0>(candidate) } -> std::convertible_to<double>;
  { std::get<2>(candidate) } -> std::convertible_to<std::weak_ptr<const DecisionRequest>>;
  { std::get<std::tuple_size_v<T> - 2>(candidate) } -> std::convertible_to<std::weak_ptr<Event>>;
};

/// A reward-ordered candidate collection a dispatcher can drive: stating the type of the requests its candidates
/// respond to, connectable to a mediator and iterable over CandidateElements (best first).
template <typename C>
concept CandidateCollection = requires (C& collection, Mediator* mediator) {
  { C::requestType } -> std::convertible_to<Observable::Type>;
  collection.connect(mediator);
  collection.begin() != collection.end();
  ++std::declval< decltype(collection.begin())& >();
  requires CandidateElement< std::remove_cvref_t<decltype(*collection.begin())> >;
};

/**
 * @brief Generic greedy policy dispatcher owning a concrete Candidates collection.
 *
 * Templated on the Candidates type (any CandidateCollection), which it owns by value and constructs with the evaluator,
 * its deferrals and the remaining constructor arguments. On each dispatch it iterates the reward-ordered candidates for
 * the current state (iterating them evaluates them lazily) and dispatches the best feasible decision: the front of the
 * set, or the deferral of the decision point of a feasible candidate if deferring is valued higher. A tie goes to
 * acting. The collection passes over the candidates of the decision points deferred.
 */
template <CandidateCollection Candidates>
class GreedyDispatcher : public EventDispatcher {
public:
  template <typename... Args>
  GreedyDispatcher(std::shared_ptr<Evaluator> evaluator, Args&&... args)
    : evaluator(evaluator)
    , deferrals(Candidates::requestType)
    , candidates(std::move(evaluator), deferrals, std::forward<Args>(args)...)
  {
  }

  std::shared_ptr<Event> dispatchEvent( [[maybe_unused]] const SystemState* systemState ) override {
    std::shared_ptr<Event> best;
    double bestReward = -std::numeric_limits<double>::infinity();
    std::unordered_set<const Token*> decisionPoints;   // those whose deferral has been considered
    for ( auto candidate : candidates ) {
      constexpr std::size_t eventIndex = std::tuple_size<decltype(candidate)>::value - 2;
      auto event = std::get<eventIndex>(candidate).lock();
      if ( !event || std::get<0>(candidate) <= -std::numeric_limits<double>::infinity() ) {
        // the candidate is infeasible, no need to inspect others
        break;
      }
      if ( !best ) {
        // the first candidate is the best way of acting
        best = event;
        bestReward = std::get<0>(candidate);
      }
      auto request = std::get<2>(candidate).lock();
      auto decisionPoint = Deferrals::decisionPoint(request->token);
      if ( !Deferrals::deferralOf(decisionPoint) || !decisionPoints.insert(decisionPoint).second ) {
        continue;
      }
      if ( auto deferral = deferrals.createDecision(request.get(), evaluator.get()); deferral && deferral->reward().value() > bestReward ) {
        best = deferral;
        bestReward = deferral->reward().value();
      }
    }
    return best;
  }

  void connect(Mediator* mediator) override {
    deferrals.connect(mediator);    // the deferrals subscribe to the decisions announced and to what ends a deferral
    candidates.connect(mediator);   // the candidates subscribe to their request type and DataUpdate
    EventDispatcher::connect(mediator);
  }

protected:
  std::shared_ptr<Evaluator> evaluator; ///< Evaluates the deferrals; shared with the candidates
  Deferrals deferrals; ///< The decision points deferred; declared before the candidates, which read them
  Candidates candidates;
};

} // namespace BPMNOS::Execution

#endif // BPMNOS_Execution_GreedyDispatcher_H

#ifndef BPMNOS_Execution_Deferrals_H
#define BPMNOS_Execution_Deferrals_H

#include <bpmn++.h>
#include <memory>
#include <tuple>
#include <unordered_map>
#include <vector>
#include "execution/engine/src/Observer.h"
#include "execution/engine/src/Notifier.h"
#include "execution/engine/src/Token.h"
#include "execution/engine/src/DecisionRequest.h"
#include "model/bpmnos/src/extensionElements/Deferral.h"

namespace BPMNOS::Execution {

class SystemState;
struct DataUpdate;
class Message;
class Evaluator;
struct DeferralDecision;

/**
 * @brief The deferred decision points of one kind of decision, each held back until a reconsideration.
 *
 * A decision point is the performer of sequential activities for their entries, a catch event for the delivery of a
 * message, or a decision task for its choice, and is represented by its token: the performer token, the token at the
 * catch event or the token at the decision task. A token at a sequential activity is resolved to its performer token,
 * so that deferring it and asking whether it is deferred concern its performer. Deferring a decision point defers each
 * of its pending requests, for a performer the entry requests of every token awaiting entry at it, together with the
 * deferral of the model stated for the decision point.
 *
 * A deferral ends at its first reconsideration, which reaches the deferrals as a notification: a new request at the
 * decision point, a new message which may be delivered to a deferred catch event, a data update naming an observed
 * attribute of the deferral, a data update touching an attribute the condition reads after which the condition no
 * longer holds, and a clock tick at which the deferral is no longer admissible. A deferral whose requests have all
 * expired withholds nothing and is removed when next met. An installed system state ends every deferral, since none of
 * the deferred tokens exists in it.
 *
 * Whether a decision point is deferred is decided by a @ref DeferralDecision, which a dispatcher ranks among the other
 * decisions. The deferrals create this decision and defer the decision point once the decision is announced.
 */
class Deferrals : public Observer {
public:
  /// @param requestType The type of the requests whose decision points are deferred: entry, choice or message delivery requests.
  explicit Deferrals(Observable::Type requestType);

  /// The deferred requests of a decision point and the deferral of the model holding them back.
  using Entry = std::tuple< std::vector< std::weak_ptr<const DecisionRequest> >, const BPMNOS::Model::Deferral* >;

  void connect(Notifier* notifier);
  void notice(const Observable* observable) override;

  /**
   * @brief Defers the decision point of the token, a token at a sequential activity being resolved to its performer
   * token.
   *
   * @throws std::runtime_error if the decision point has no pending request or the model states no deferral for it.
   */
  void defer(const Token* token);

  /**
   * @brief Returns the evaluated decision to defer the decision point of the request, nullptr if it may not be deferred,
   * that is if the model states no deferral for it, no reconsideration can come, or the evaluator finds it infeasible.
   */
  std::shared_ptr<DeferralDecision> createDecision(const DecisionRequest* request, Evaluator* evaluator) const;

  /// @brief Returns true if the decision point of the token is deferred, a token at a sequential activity being
  /// resolved to its performer token.
  bool isDeferred(const Token* token) const;

  /**
   * @brief Returns true if a reconsideration of the deferral can still come: if the deferral depends on time, if the
   * system state awaits an event, or if the data provider of the scenario expects data.
   */
  bool isAdmissible(const BPMNOS::Model::Deferral* deferral) const;

  /// @brief Returns the deferred decision points by their tokens.
  const std::unordered_map< const Token*, Entry >& getDeferrals() const;

  /**
   * @brief Returns the token representing the decision point of the token: the performer token for a token awaiting
   * entry at a sequential activity, and the token itself otherwise.
   */
  static const Token* decisionPoint(const Token* token);

  /**
   * @brief Returns the deferral the model states for the decision point represented by the token, nullptr if none: that
   * of the choice guidance for a token holding a choice request, that of the message guidance for a token holding a
   * delivery request, and that of the performer otherwise.
   */
  static const BPMNOS::Model::Deferral* deferralOf(const Token* token);

private:
  const Observable::Type requestType;
  std::unordered_map< const Token*, Entry > deferrals;
  const SystemState* systemState = nullptr;

  void dataUpdate(const DataUpdate* update);
  void message(const Message* message);
  /// Returns true if a request of the entry has not expired, so that its token exists.
  static bool isAlive(const Entry& entry);
  /// Returns the instance of the token representing a decision point.
  static BPMNOS::number instanceOf(const Token* token);
};

} // namespace BPMNOS::Execution

#endif // BPMNOS_Execution_Deferrals_H

/*****************************************************************************/
// Copyright (c) 2020-2025 Yuji KOGUMA
// Released under the MIT license
// https://opensource.org/licenses/mit-license.php
/*****************************************************************************/
//
// C ABI bindings for printemps. Only the Model<int, double> instantiation is
// exposed (alias IPModel in C++), matching the pybind11 Python bindings.
//
// The opaque handles declared in printemps.h are reinterpret_cast aliases for
// the underlying C++ objects:
//   - model / option / linear_expr / result handles own a heap-allocated C++
//     object and are released by their *_free function.
//   - proxy and value-proxy handles borrow references that live inside the
//     owning model or result; they must not be freed.
//
// Every exported function clears the thread-local error buffer, wraps its body
// in PRINTEMPS_TRY / PRINTEMPS_CATCH so no C++ exception crosses the ABI, and
// returns a printemps_status_t.

#include "printemps_c.h"

#include <new>
#include <stdexcept>
#include <string>
#include <vector>

#include <printemps.h>

namespace pp = printemps;
namespace mc = printemps::model_component;

using Model     = pp::model::Model<int, double>;
using Var       = mc::Variable<int, double>;
using VarProxy  = mc::VariableProxy<int, double>;
using Expr      = mc::Expression<int, double>;
using ExprProxy = mc::ExpressionProxy<int, double>;
using Cons      = mc::Constraint<int, double>;
using ConsProxy = mc::ConstraintProxy<int, double>;
using Option    = pp::option::Option;
using Result    = pp::solver::Result<int, double>;
using IntValueProxy    = pp::multi_array::ValueProxy<int>;
using DoubleValueProxy = pp::multi_array::ValueProxy<double>;

/*****************************************************************************/
/* Error handling                                                            */
/*****************************************************************************/
namespace {
thread_local std::string g_last_error;
}  // namespace

#define PRINTEMPS_TRY    \
    g_last_error.clear(); \
    try {
#define PRINTEMPS_CATCH                                       \
    }                                                         \
    catch (const std::invalid_argument &e) {                 \
        g_last_error = e.what();                              \
        return PRINTEMPS_ERROR_INVALID_ARGUMENT;             \
    }                                                         \
    catch (const std::exception &e) {                        \
        g_last_error = e.what();                              \
        return PRINTEMPS_ERROR_RUNTIME;                      \
    }                                                         \
    catch (...) {                                            \
        g_last_error = "unknown error";                      \
        return PRINTEMPS_ERROR_UNKNOWN;                      \
    }

#define PRINTEMPS_REQUIRE(condition, message)         \
    do {                                              \
        if (!(condition)) {                           \
            g_last_error = (message);                 \
            return PRINTEMPS_ERROR_INVALID_ARGUMENT;  \
        }                                             \
    } while (0)

/*****************************************************************************/
/* Handle <-> C++ pointer casts                                              */
/*****************************************************************************/
namespace {

inline Model     *as_cpp(printemps_model_t *p) { return reinterpret_cast<Model *>(p); }
inline VarProxy  *as_cpp(printemps_variable_proxy_t *p) { return reinterpret_cast<VarProxy *>(p); }
inline const VarProxy *as_cpp(const printemps_variable_proxy_t *p) { return reinterpret_cast<const VarProxy *>(p); }
inline ExprProxy *as_cpp(printemps_expression_proxy_t *p) { return reinterpret_cast<ExprProxy *>(p); }
inline ConsProxy *as_cpp(printemps_constraint_proxy_t *p) { return reinterpret_cast<ConsProxy *>(p); }
inline Expr      *as_cpp(printemps_linear_expr_t *p) { return reinterpret_cast<Expr *>(p); }
inline const Expr *as_cpp(const printemps_linear_expr_t *p) { return reinterpret_cast<const Expr *>(p); }
inline Option    *as_cpp(printemps_option_t *p) { return reinterpret_cast<Option *>(p); }
inline Result    *as_cpp(printemps_result_t *p) { return reinterpret_cast<Result *>(p); }
inline const Result *as_cpp(const printemps_result_t *p) { return reinterpret_cast<const Result *>(p); }
inline const IntValueProxy *as_cpp(const printemps_int_value_proxy_t *p) { return reinterpret_cast<const IntValueProxy *>(p); }
inline const DoubleValueProxy *as_cpp(const printemps_double_value_proxy_t *p) { return reinterpret_cast<const DoubleValueProxy *>(p); }

inline printemps_model_t            *as_handle(Model *p) { return reinterpret_cast<printemps_model_t *>(p); }
inline printemps_variable_proxy_t   *as_handle(VarProxy *p) { return reinterpret_cast<printemps_variable_proxy_t *>(p); }
inline printemps_expression_proxy_t *as_handle(ExprProxy *p) { return reinterpret_cast<printemps_expression_proxy_t *>(p); }
inline printemps_constraint_proxy_t *as_handle(ConsProxy *p) { return reinterpret_cast<printemps_constraint_proxy_t *>(p); }
inline printemps_linear_expr_t      *as_handle(Expr *p) { return reinterpret_cast<printemps_linear_expr_t *>(p); }
inline printemps_option_t           *as_handle(Option *p) { return reinterpret_cast<printemps_option_t *>(p); }
inline printemps_result_t           *as_handle(Result *p) { return reinterpret_cast<printemps_result_t *>(p); }
inline printemps_int_value_proxy_t  *as_handle(const IntValueProxy *p) { return reinterpret_cast<printemps_int_value_proxy_t *>(const_cast<IntValueProxy *>(p)); }
inline printemps_double_value_proxy_t *as_handle(const DoubleValueProxy *p) { return reinterpret_cast<printemps_double_value_proxy_t *>(const_cast<DoubleValueProxy *>(p)); }

inline std::vector<int> to_index_vector(const int *index, int ndim) {
    return std::vector<int>(index, index + ndim);
}

/* dot() is a non-const member; the C API takes a const proxy because it does
 * not mutate the proxy, so const_cast is safe here. */
inline VarProxy *mutable_proxy(const printemps_variable_proxy_t *p) {
    return const_cast<VarProxy *>(as_cpp(p));
}

}  // namespace

/*****************************************************************************/
/* Library information / error reporting                                     */
/*****************************************************************************/
const char *printemps_version(void) {
    return pp::constant::VERSION.c_str();
}

const char *printemps_last_error_message(void) {
    return g_last_error.c_str();
}

/*****************************************************************************/
/* Model lifecycle                                                           */
/*****************************************************************************/
printemps_status_t printemps_model_create(printemps_model_t **out_model) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(out_model != nullptr, "out_model must not be NULL.");
    *out_model = as_handle(new Model());
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_named(const char         *name,
                                                printemps_model_t **out_model) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(name != nullptr, "name must not be NULL.");
    PRINTEMPS_REQUIRE(out_model != nullptr, "out_model must not be NULL.");
    *out_model = as_handle(new Model(std::string(name)));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_free(printemps_model_t *model) {
    PRINTEMPS_TRY
    delete as_cpp(model);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Variable creation                                                         */
/*****************************************************************************/
printemps_status_t printemps_model_create_variable(
    printemps_model_t *model, const char *name,
    printemps_variable_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_variable(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_variable_bounded(
    printemps_model_t *model, const char *name, int lower, int upper,
    printemps_variable_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_variable(name, lower, upper));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_variables(
    printemps_model_t *model, const char *name, int count, int lower,
    int upper, printemps_variable_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy =
        as_handle(&as_cpp(model)->create_variables(name, count, lower, upper));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_variables_nd(
    printemps_model_t *model, const char *name, const int *shape, int ndim,
    int lower, int upper, printemps_variable_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && shape && out_proxy && ndim > 0,
                      "NULL or invalid argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_variables(
        name, to_index_vector(shape, ndim), lower, upper));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_variable_proxy_num_elements(
    const printemps_variable_proxy_t *proxy, int *out_count) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_count, "NULL argument.");
    *out_count = as_cpp(proxy)->number_of_elements();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_variable_proxy_num_dimensions(
    const printemps_variable_proxy_t *proxy, int *out_ndim) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_ndim, "NULL argument.");
    *out_ndim = as_cpp(proxy)->number_of_dimensions();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_variable_proxy_shape(
    const printemps_variable_proxy_t *proxy, int *out_shape, int *out_ndim) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_ndim, "NULL argument.");
    const auto shape = as_cpp(proxy)->shape();
    *out_ndim        = static_cast<int>(shape.size());
    if (out_shape != nullptr) {
        for (std::size_t i = 0; i < shape.size(); i++) {
            out_shape[i] = shape[i];
        }
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_variable_proxy_set_bound(
    printemps_variable_proxy_t *proxy, int lower, int upper) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy, "NULL argument.");
    as_cpp(proxy)->set_bound(lower, upper);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Expression / constraint slots                                             */
/*****************************************************************************/
printemps_status_t printemps_model_create_expression(
    printemps_model_t *model, const char *name,
    printemps_expression_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_expression(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_expressions(
    printemps_model_t *model, const char *name, int count,
    printemps_expression_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_expressions(name, count));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_expressions_nd(
    printemps_model_t *model, const char *name, const int *shape, int ndim,
    printemps_expression_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && shape && out_proxy && ndim > 0,
                      "NULL or invalid argument.");
    *out_proxy = as_handle(
        &as_cpp(model)->create_expressions(name, to_index_vector(shape, ndim)));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_constraint(
    printemps_model_t *model, const char *name,
    printemps_constraint_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_constraint(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_constraints(
    printemps_model_t *model, const char *name, int count,
    printemps_constraint_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(model)->create_constraints(name, count));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_constraints_nd(
    printemps_model_t *model, const char *name, const int *shape, int ndim,
    printemps_constraint_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && shape && out_proxy && ndim > 0,
                      "NULL or invalid argument.");
    *out_proxy = as_handle(
        &as_cpp(model)->create_constraints(name, to_index_vector(shape, ndim)));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_expression_proxy_set(
    printemps_expression_proxy_t *proxy, int flat_index,
    const printemps_linear_expr_t *expr) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && expr, "NULL argument.");
    (*as_cpp(proxy))[flat_index] = *as_cpp(expr);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Linear expression builder                                                 */
/*****************************************************************************/
printemps_status_t printemps_linear_expr_create(
    printemps_linear_expr_t **out_expr) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(out_expr != nullptr, "out_expr must not be NULL.");
    *out_expr = as_handle(new Expr(Expr::create_instance()));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_free(printemps_linear_expr_t *expr) {
    PRINTEMPS_TRY
    delete as_cpp(expr);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_term(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    int flat_index, double coefficient) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr && proxy, "NULL argument.");
    Var &variable = (*mutable_proxy(proxy))[flat_index];
    *as_cpp(expr) += variable.to_expression() * coefficient;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_term_nd(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const int *index, int ndim, double coefficient) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr && proxy && index && ndim > 0,
                      "NULL or invalid argument.");
    Var &variable = (*mutable_proxy(proxy))(to_index_vector(index, ndim));
    *as_cpp(expr) += variable.to_expression() * coefficient;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_constant(
    printemps_linear_expr_t *expr, double value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr, "NULL argument.");
    *as_cpp(expr) += value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_sum(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    double coefficient) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr && proxy, "NULL argument.");
    *as_cpp(expr) += as_cpp(proxy)->sum() * coefficient;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_partial_sum(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const int *index, int ndim, double coefficient) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr && proxy && index && ndim > 0,
                      "NULL or invalid argument.");
    *as_cpp(expr) += as_cpp(proxy)->sum(to_index_vector(index, ndim)) *
                     coefficient;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_dot(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const double *coefficients, int count) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr && proxy && coefficients && count > 0,
                      "NULL or invalid argument.");
    std::vector<double> coeffs(coefficients, coefficients + count);
    *as_cpp(expr) += mutable_proxy(proxy)->dot(coeffs);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_linear_expr_add_dot_indexed(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const int *index, int ndim, const double *coefficients, int count) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(expr && proxy && index && coefficients && ndim > 0 &&
                          count > 0,
                      "NULL or invalid argument.");
    std::vector<double> coeffs(coefficients, coefficients + count);
    *as_cpp(expr) +=
        mutable_proxy(proxy)->dot(to_index_vector(index, ndim), coeffs);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Objective and constraints                                                 */
/*****************************************************************************/
printemps_status_t printemps_model_minimize(
    printemps_model_t *model, const printemps_linear_expr_t *expr) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && expr, "NULL argument.");
    as_cpp(model)->minimize(*as_cpp(expr));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_maximize(
    printemps_model_t *model, const printemps_linear_expr_t *expr) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && expr, "NULL argument.");
    as_cpp(model)->maximize(*as_cpp(expr));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_constraint_proxy_set(
    printemps_constraint_proxy_t *proxy, int flat_index,
    const printemps_linear_expr_t *expr, printemps_constraint_sense_t sense,
    double rhs) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && expr, "NULL argument.");
    const Expr &e = *as_cpp(expr);
    switch (sense) {
        case PRINTEMPS_CONSTRAINT_LESS:
            (*as_cpp(proxy))[flat_index] = (e <= rhs);
            break;
        case PRINTEMPS_CONSTRAINT_EQUAL:
            (*as_cpp(proxy))[flat_index] = (e == rhs);
            break;
        case PRINTEMPS_CONSTRAINT_GREATER:
            (*as_cpp(proxy))[flat_index] = (e >= rhs);
            break;
        default:
            g_last_error = "invalid constraint sense.";
            return PRINTEMPS_ERROR_INVALID_ARGUMENT;
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_model_create_selection_constraint(
    printemps_model_t *model, const char *name,
    const printemps_variable_proxy_t *proxy, const int *index, int ndim,
    printemps_constraint_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && name && proxy && out_proxy, "NULL argument.");
    if (index != nullptr && ndim > 0) {
        *out_proxy = as_handle(&as_cpp(model)->create_constraint(
            name, as_cpp(proxy)->selection(to_index_vector(index, ndim))));
    } else {
        *out_proxy = as_handle(
            &as_cpp(model)->create_constraint(name, as_cpp(proxy)->selection()));
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_constraint_proxy_num_elements(
    const printemps_constraint_proxy_t *proxy, int *out_count) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_count, "NULL argument.");
    *out_count =
        reinterpret_cast<const ConsProxy *>(proxy)->number_of_elements();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Options                                                                   */
/*****************************************************************************/
printemps_status_t printemps_option_create(printemps_option_t **out_option) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(out_option != nullptr, "out_option must not be NULL.");
    *out_option = as_handle(new Option());
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_create_from_json(
    const char *json_path, printemps_option_t **out_option) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(json_path && out_option, "NULL argument.");
    *out_option = as_handle(new Option(std::string(json_path)));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_setup(printemps_option_t *option,
                                          const char        *json_path) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option && json_path, "NULL argument.");
    as_cpp(option)->setup(std::string(json_path));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_free(printemps_option_t *option) {
    PRINTEMPS_TRY
    delete as_cpp(option);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_iteration_max(printemps_option_t *option,
                                                      int value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->general.iteration_max = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_time_max(printemps_option_t *option,
                                                 double value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->general.time_max = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_time_offset(printemps_option_t *option,
                                                    double value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->general.time_offset = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_seed(printemps_option_t *option,
                                             int value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->general.seed = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_target_objective(
    printemps_option_t *option, double value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->general.target_objective_value = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_verbose(printemps_option_t *option,
                                                printemps_verbose_t value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    namespace v = pp::option::verbose;
    switch (value) {
        case PRINTEMPS_VERBOSE_OFF:     as_cpp(option)->output.verbose = v::Off; break;
        case PRINTEMPS_VERBOSE_WARNING: as_cpp(option)->output.verbose = v::Warning; break;
        case PRINTEMPS_VERBOSE_OUTER:   as_cpp(option)->output.verbose = v::Outer; break;
        case PRINTEMPS_VERBOSE_INNER:   as_cpp(option)->output.verbose = v::Inner; break;
        case PRINTEMPS_VERBOSE_FULL:    as_cpp(option)->output.verbose = v::Full; break;
        case PRINTEMPS_VERBOSE_DEBUG:   as_cpp(option)->output.verbose = v::Debug; break;
        default:
            g_last_error = "invalid verbose level.";
            return PRINTEMPS_ERROR_INVALID_ARGUMENT;
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_selection_mode(
    printemps_option_t *option, printemps_selection_mode_t value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    namespace s = pp::option::selection_mode;
    switch (value) {
        case PRINTEMPS_SELECTION_MODE_OFF:         as_cpp(option)->neighborhood.selection_mode = s::Off; break;
        case PRINTEMPS_SELECTION_MODE_DEFINED:     as_cpp(option)->neighborhood.selection_mode = s::Defined; break;
        case PRINTEMPS_SELECTION_MODE_SMALLER:     as_cpp(option)->neighborhood.selection_mode = s::Smaller; break;
        case PRINTEMPS_SELECTION_MODE_LARGER:      as_cpp(option)->neighborhood.selection_mode = s::Larger; break;
        case PRINTEMPS_SELECTION_MODE_INDEPENDENT: as_cpp(option)->neighborhood.selection_mode = s::Independent; break;
        case PRINTEMPS_SELECTION_MODE_USER_DEFINED:as_cpp(option)->neighborhood.selection_mode = s::UserDefined; break;
        default:
            g_last_error = "invalid selection mode.";
            return PRINTEMPS_ERROR_INVALID_ARGUMENT;
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_tabu_search_iteration_max(
    printemps_option_t *option, int value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->tabu_search.iteration_max = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_tabu_search_time_max(
    printemps_option_t *option, double value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->tabu_search.time_max = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_initial_tabu_tenure(
    printemps_option_t *option, int value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    as_cpp(option)->tabu_search.initial_tabu_tenure = value;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_option_set_tabu_mode(printemps_option_t   *option,
                                                  printemps_tabu_mode_t value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(option, "NULL argument.");
    namespace t = pp::option::tabu_mode;
    switch (value) {
        case PRINTEMPS_TABU_MODE_ALL: as_cpp(option)->tabu_search.tabu_mode = t::All; break;
        case PRINTEMPS_TABU_MODE_ANY: as_cpp(option)->tabu_search.tabu_mode = t::Any; break;
        default:
            g_last_error = "invalid tabu mode.";
            return PRINTEMPS_ERROR_INVALID_ARGUMENT;
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Solve                                                                     */
/*****************************************************************************/
printemps_status_t printemps_solve(printemps_model_t        *model,
                                   const printemps_option_t *option,
                                   printemps_result_t      **out_result) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(model && out_result, "NULL argument.");
    if (option != nullptr) {
        *out_result = as_handle(new Result(pp::solver::solve(
            as_cpp(model), *reinterpret_cast<const Option *>(option))));
    } else {
        *out_result = as_handle(new Result(pp::solver::solve(as_cpp(model))));
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_free(printemps_result_t *result) {
    PRINTEMPS_TRY
    delete as_cpp(result);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

/*****************************************************************************/
/* Result accessors                                                          */
/*****************************************************************************/
printemps_status_t printemps_result_objective(const printemps_result_t *result,
                                              double *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && out_value, "NULL argument.");
    *out_value = as_cpp(result)->solution.objective();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_total_violation(
    const printemps_result_t *result, double *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && out_value, "NULL argument.");
    *out_value = as_cpp(result)->solution.total_violation();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_is_feasible(
    const printemps_result_t *result, int *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && out_value, "NULL argument.");
    *out_value = as_cpp(result)->solution.is_feasible() ? 1 : 0;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_elapsed_time(
    const printemps_result_t *result, double *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && out_value, "NULL argument.");
    *out_value = as_cpp(result)->status.elapsed_time;
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_status_int(
    const printemps_result_t *result, printemps_status_field_t field,
    long *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && out_value, "NULL argument.");
    const auto &status = as_cpp(result)->status;
    switch (field) {
        case PRINTEMPS_STATUS_NUMBER_OF_VARIABLES:
            *out_value = status.number_of_variables;
            break;
        case PRINTEMPS_STATUS_NUMBER_OF_CONSTRAINTS:
            *out_value = status.number_of_constraints;
            break;
        case PRINTEMPS_STATUS_NUMBER_OF_LAGRANGE_DUAL_ITERATIONS:
            *out_value = status.number_of_lagrange_dual_iterations;
            break;
        case PRINTEMPS_STATUS_NUMBER_OF_LOCAL_SEARCH_ITERATIONS:
            *out_value = status.number_of_local_search_iterations;
            break;
        case PRINTEMPS_STATUS_NUMBER_OF_TABU_SEARCH_ITERATIONS:
            *out_value = status.number_of_tabu_search_iterations;
            break;
        default:
            g_last_error = "invalid status field.";
            return PRINTEMPS_ERROR_INVALID_ARGUMENT;
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_variables(
    const printemps_result_t *result, const char *name,
    printemps_int_value_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(result)->solution.variables(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_expressions(
    const printemps_result_t *result, const char *name,
    printemps_double_value_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(result)->solution.expressions(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_constraints(
    const printemps_result_t *result, const char *name,
    printemps_double_value_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(result)->solution.constraints(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_violations(
    const printemps_result_t *result, const char *name,
    printemps_double_value_proxy_t **out_proxy) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && name && out_proxy, "NULL argument.");
    *out_proxy = as_handle(&as_cpp(result)->solution.violations(name));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_int_value_proxy_value(
    const printemps_int_value_proxy_t *proxy, int flat_index, int *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_value, "NULL argument.");
    *out_value = as_cpp(proxy)->flat_indexed_values(flat_index);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_int_value_proxy_value_nd(
    const printemps_int_value_proxy_t *proxy, const int *index, int ndim,
    int *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && index && out_value && ndim > 0,
                      "NULL or invalid argument.");
    *out_value = as_cpp(proxy)->values(to_index_vector(index, ndim));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_int_value_proxy_num_elements(
    const printemps_int_value_proxy_t *proxy, int *out_count) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_count, "NULL argument.");
    *out_count = as_cpp(proxy)->number_of_elements();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_int_value_proxy_shape(
    const printemps_int_value_proxy_t *proxy, int *out_shape, int *out_ndim) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_ndim, "NULL argument.");
    const auto shape = as_cpp(proxy)->shape();
    *out_ndim        = static_cast<int>(shape.size());
    if (out_shape != nullptr) {
        for (std::size_t i = 0; i < shape.size(); i++) out_shape[i] = shape[i];
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_double_value_proxy_value(
    const printemps_double_value_proxy_t *proxy, int flat_index,
    double *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_value, "NULL argument.");
    *out_value = as_cpp(proxy)->flat_indexed_values(flat_index);
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_double_value_proxy_value_nd(
    const printemps_double_value_proxy_t *proxy, const int *index, int ndim,
    double *out_value) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && index && out_value && ndim > 0,
                      "NULL or invalid argument.");
    *out_value = as_cpp(proxy)->values(to_index_vector(index, ndim));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_double_value_proxy_num_elements(
    const printemps_double_value_proxy_t *proxy, int *out_count) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_count, "NULL argument.");
    *out_count = as_cpp(proxy)->number_of_elements();
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_double_value_proxy_shape(
    const printemps_double_value_proxy_t *proxy, int *out_shape,
    int *out_ndim) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(proxy && out_ndim, "NULL argument.");
    const auto shape = as_cpp(proxy)->shape();
    *out_ndim        = static_cast<int>(shape.size());
    if (out_shape != nullptr) {
        for (std::size_t i = 0; i < shape.size(); i++) out_shape[i] = shape[i];
    }
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_write_json_by_name(
    const printemps_result_t *result, const char *path) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && path, "NULL argument.");
    as_cpp(result)->solution.write_json_by_name(std::string(path));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_write_json_by_array(
    const printemps_result_t *result, const char *path) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && path, "NULL argument.");
    as_cpp(result)->solution.write_json_by_array(std::string(path));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

printemps_status_t printemps_result_write_solution(
    const printemps_result_t *result, const char *path) {
    PRINTEMPS_TRY
    PRINTEMPS_REQUIRE(result && path, "NULL argument.");
    as_cpp(result)->solution.write_solution(std::string(path));
    return PRINTEMPS_OK;
    PRINTEMPS_CATCH
}

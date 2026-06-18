/*****************************************************************************/
// Copyright (c) 2020-2025 Yuji KOGUMA
// Released under the MIT license
// https://opensource.org/licenses/mit-license.php
/*****************************************************************************/
/*
 * C ABI bindings for the printemps C++ header-only integer optimization
 * solver.
 *
 * Only the Model<int, double> instantiation (alias IPModel in C++) is
 * exposed, matching the pybind11 Python bindings and the standalone
 * executable.
 *
 * Conventions
 * -----------
 * - Every symbol is prefixed with "printemps_" and uses snake_case.
 * - Almost every function returns a printemps_status_t. PRINTEMPS_OK (0)
 *   indicates success; any other value indicates an error and a human
 *   readable description is available from printemps_last_error_message().
 *   Output values are returned through pointer arguments.
 * - Handles are opaque pointers. Model owns the variable / expression /
 *   constraint proxies it creates; those proxy handles must NOT be freed
 *   individually and become invalid once their owning model is freed.
 *   printemps_model_t, printemps_linear_expr_t, printemps_option_t and
 *   printemps_result_t are created and freed explicitly by the caller.
 *   Value proxies and status accessors borrow from a printemps_result_t and
 *   remain valid only while that result is alive.
 *
 * Linear expressions
 * -------------------
 * printemps is a linear solver, so expressions and constraints are built
 * with a linear-expression builder: accumulate (variable, coefficient)
 * terms plus a constant into a printemps_linear_expr_t, then use it as an
 * objective (minimize / maximize) or turn it into a constraint with a sense
 * and a right-hand side.
 */
#ifndef PRINTEMPS_C_H
#define PRINTEMPS_C_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*****************************************************************************/
/* Status / error codes                                                      */
/*****************************************************************************/
typedef enum printemps_status_t {
    PRINTEMPS_OK = 0,
    PRINTEMPS_ERROR_INVALID_ARGUMENT = 1,
    PRINTEMPS_ERROR_RUNTIME = 2,
    PRINTEMPS_ERROR_UNKNOWN = 3
} printemps_status_t;

/*****************************************************************************/
/* Enumerations (mirror the C++ enums)                                       */
/*****************************************************************************/
typedef enum printemps_constraint_sense_t {
    PRINTEMPS_CONSTRAINT_LESS = 0,    /* expr <= rhs */
    PRINTEMPS_CONSTRAINT_EQUAL = 1,   /* expr == rhs */
    PRINTEMPS_CONSTRAINT_GREATER = 2  /* expr >= rhs */
} printemps_constraint_sense_t;

typedef enum printemps_verbose_t {
    PRINTEMPS_VERBOSE_OFF = 0,
    PRINTEMPS_VERBOSE_WARNING = 1,
    PRINTEMPS_VERBOSE_OUTER = 2,
    PRINTEMPS_VERBOSE_INNER = 3,
    PRINTEMPS_VERBOSE_FULL = 4,
    PRINTEMPS_VERBOSE_DEBUG = 5
} printemps_verbose_t;

typedef enum printemps_tabu_mode_t {
    PRINTEMPS_TABU_MODE_ALL = 0,
    PRINTEMPS_TABU_MODE_ANY = 1
} printemps_tabu_mode_t;

typedef enum printemps_selection_mode_t {
    PRINTEMPS_SELECTION_MODE_OFF = 0,
    PRINTEMPS_SELECTION_MODE_DEFINED = 1,
    PRINTEMPS_SELECTION_MODE_SMALLER = 2,
    PRINTEMPS_SELECTION_MODE_LARGER = 3,
    PRINTEMPS_SELECTION_MODE_INDEPENDENT = 4,
    PRINTEMPS_SELECTION_MODE_USER_DEFINED = 5
} printemps_selection_mode_t;

/* Integer status fields readable from a result via printemps_result_status_int. */
typedef enum printemps_status_field_t {
    PRINTEMPS_STATUS_NUMBER_OF_VARIABLES = 0,
    PRINTEMPS_STATUS_NUMBER_OF_CONSTRAINTS = 1,
    PRINTEMPS_STATUS_NUMBER_OF_LAGRANGE_DUAL_ITERATIONS = 2,
    PRINTEMPS_STATUS_NUMBER_OF_LOCAL_SEARCH_ITERATIONS = 3,
    PRINTEMPS_STATUS_NUMBER_OF_TABU_SEARCH_ITERATIONS = 4
} printemps_status_field_t;

/*
 * Sentinel meaning "all elements along this axis" in multi-dimensional
 * partial indexing (sum / dot / selection). Mirrors mc::Range::All.
 */
#define PRINTEMPS_RANGE_ALL 2147483647 /* INT_MAX */

/*****************************************************************************/
/* Opaque handles                                                            */
/*****************************************************************************/
typedef struct printemps_model_t            printemps_model_t;
typedef struct printemps_variable_proxy_t   printemps_variable_proxy_t;
typedef struct printemps_expression_proxy_t printemps_expression_proxy_t;
typedef struct printemps_constraint_proxy_t printemps_constraint_proxy_t;
typedef struct printemps_linear_expr_t      printemps_linear_expr_t;
typedef struct printemps_option_t           printemps_option_t;
typedef struct printemps_result_t           printemps_result_t;
typedef struct printemps_int_value_proxy_t    printemps_int_value_proxy_t;
typedef struct printemps_double_value_proxy_t printemps_double_value_proxy_t;

/*****************************************************************************/
/* Library information / error reporting                                     */
/*****************************************************************************/
/* Returns the printemps version string (e.g. "v2.8.0"). Never NULL. */
const char *printemps_version(void);

/*
 * Returns a human-readable description of the most recent error on the
 * calling thread, or an empty string if the last call succeeded. The
 * returned pointer is owned by the library (thread-local) and remains valid
 * until the next printemps_* call on the same thread.
 */
const char *printemps_last_error_message(void);

/*****************************************************************************/
/* Model lifecycle                                                           */
/*****************************************************************************/
printemps_status_t printemps_model_create(printemps_model_t **out_model);
printemps_status_t printemps_model_create_named(const char         *name,
                                                printemps_model_t **out_model);
printemps_status_t printemps_model_free(printemps_model_t *model);

/*****************************************************************************/
/* Variable creation                                                         */
/*****************************************************************************/
/* Scalar variable (unbounded). */
printemps_status_t printemps_model_create_variable(
    printemps_model_t *model, const char *name,
    printemps_variable_proxy_t **out_proxy);

/* Scalar variable with bounds [lower, upper]. */
printemps_status_t printemps_model_create_variable_bounded(
    printemps_model_t *model, const char *name, int lower, int upper,
    printemps_variable_proxy_t **out_proxy);

/* One-dimensional array of `count` variables with bounds [lower, upper]. */
printemps_status_t printemps_model_create_variables(
    printemps_model_t *model, const char *name, int count, int lower,
    int upper, printemps_variable_proxy_t **out_proxy);

/*
 * Multi-dimensional array of variables. `shape` has `ndim` entries; bounds
 * [lower, upper] apply to every element.
 */
printemps_status_t printemps_model_create_variables_nd(
    printemps_model_t *model, const char *name, const int *shape, int ndim,
    int lower, int upper, printemps_variable_proxy_t **out_proxy);

/* Variable proxy introspection. */
printemps_status_t printemps_variable_proxy_num_elements(
    const printemps_variable_proxy_t *proxy, int *out_count);
printemps_status_t printemps_variable_proxy_num_dimensions(
    const printemps_variable_proxy_t *proxy, int *out_ndim);
/*
 * Writes the shape into out_shape (must hold at least num_dimensions ints).
 * If out_shape is NULL, only *out_ndim is written, allowing a size query.
 */
printemps_status_t printemps_variable_proxy_shape(
    const printemps_variable_proxy_t *proxy, int *out_shape, int *out_ndim);
printemps_status_t printemps_variable_proxy_set_bound(
    printemps_variable_proxy_t *proxy, int lower, int upper);

/*****************************************************************************/
/* Expression and constraint slots (for full parity with the C++ API)       */
/*****************************************************************************/
printemps_status_t printemps_model_create_expression(
    printemps_model_t *model, const char *name,
    printemps_expression_proxy_t **out_proxy);
printemps_status_t printemps_model_create_expressions(
    printemps_model_t *model, const char *name, int count,
    printemps_expression_proxy_t **out_proxy);
printemps_status_t printemps_model_create_expressions_nd(
    printemps_model_t *model, const char *name, const int *shape, int ndim,
    printemps_expression_proxy_t **out_proxy);

printemps_status_t printemps_model_create_constraint(
    printemps_model_t *model, const char *name,
    printemps_constraint_proxy_t **out_proxy);
printemps_status_t printemps_model_create_constraints(
    printemps_model_t *model, const char *name, int count,
    printemps_constraint_proxy_t **out_proxy);
printemps_status_t printemps_model_create_constraints_nd(
    printemps_model_t *model, const char *name, const int *shape, int ndim,
    printemps_constraint_proxy_t **out_proxy);

/* Assign a single expression slot: expr_proxy(flat_index) = linear_expr. */
printemps_status_t printemps_expression_proxy_set(
    printemps_expression_proxy_t *proxy, int flat_index,
    const printemps_linear_expr_t *expr);

/*****************************************************************************/
/* Linear expression builder                                                 */
/*****************************************************************************/
printemps_status_t printemps_linear_expr_create(
    printemps_linear_expr_t **out_expr);
printemps_status_t printemps_linear_expr_free(printemps_linear_expr_t *expr);

/* Add coefficient * variable, where the variable is proxy[flat_index]. */
printemps_status_t printemps_linear_expr_add_term(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    int flat_index, double coefficient);
/* Same, but the variable is addressed by a multi-dimensional index. */
printemps_status_t printemps_linear_expr_add_term_nd(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const int *index, int ndim, double coefficient);
/* Add a constant term. */
printemps_status_t printemps_linear_expr_add_constant(
    printemps_linear_expr_t *expr, double value);

/*
 * Convenience aggregations mirroring the C++ proxy helpers. They add the
 * corresponding terms (each scaled by `coefficient` for add_sum) to `expr`.
 */
printemps_status_t printemps_linear_expr_add_sum(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    double coefficient);
/* Partial sum over a multi-dimensional index using PRINTEMPS_RANGE_ALL. */
printemps_status_t printemps_linear_expr_add_partial_sum(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const int *index, int ndim, double coefficient);
/* dot product with a 1-D variable proxy: sum_i coefficients[i] * proxy[i]. */
printemps_status_t printemps_linear_expr_add_dot(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const double *coefficients, int count);
/* dot product over a partial (Range::All) multi-dimensional slice. */
printemps_status_t printemps_linear_expr_add_dot_indexed(
    printemps_linear_expr_t *expr, const printemps_variable_proxy_t *proxy,
    const int *index, int ndim, const double *coefficients, int count);

/*****************************************************************************/
/* Objective and constraints                                                 */
/*****************************************************************************/
printemps_status_t printemps_model_minimize(
    printemps_model_t *model, const printemps_linear_expr_t *expr);
printemps_status_t printemps_model_maximize(
    printemps_model_t *model, const printemps_linear_expr_t *expr);

/*
 * Assign a constraint slot: constraint_proxy(flat_index) = (expr <sense> rhs).
 */
printemps_status_t printemps_constraint_proxy_set(
    printemps_constraint_proxy_t *proxy, int flat_index,
    const printemps_linear_expr_t *expr, printemps_constraint_sense_t sense,
    double rhs);

/*
 * Create a selection constraint (sum of the proxy's variables == 1, tagged as
 * a Selection constraint). `index`/`ndim` may be NULL/0 for the full proxy,
 * or specify a partial slice with PRINTEMPS_RANGE_ALL.
 */
printemps_status_t printemps_model_create_selection_constraint(
    printemps_model_t *model, const char *name,
    const printemps_variable_proxy_t *proxy, const int *index, int ndim,
    printemps_constraint_proxy_t **out_proxy);

printemps_status_t printemps_constraint_proxy_num_elements(
    const printemps_constraint_proxy_t *proxy, int *out_count);

/*****************************************************************************/
/* Solver options                                                            */
/*****************************************************************************/
printemps_status_t printemps_option_create(printemps_option_t **out_option);
printemps_status_t printemps_option_create_from_json(
    const char *json_path, printemps_option_t **out_option);
printemps_status_t printemps_option_setup(printemps_option_t *option,
                                          const char        *json_path);
printemps_status_t printemps_option_free(printemps_option_t *option);

printemps_status_t printemps_option_set_iteration_max(printemps_option_t *option,
                                                      int value);
printemps_status_t printemps_option_set_time_max(printemps_option_t *option,
                                                 double value);
printemps_status_t printemps_option_set_time_offset(printemps_option_t *option,
                                                    double value);
printemps_status_t printemps_option_set_seed(printemps_option_t *option,
                                             int value);
printemps_status_t printemps_option_set_target_objective(
    printemps_option_t *option, double value);
printemps_status_t printemps_option_set_verbose(printemps_option_t *option,
                                                printemps_verbose_t value);
printemps_status_t printemps_option_set_selection_mode(
    printemps_option_t *option, printemps_selection_mode_t value);
printemps_status_t printemps_option_set_tabu_search_iteration_max(
    printemps_option_t *option, int value);
printemps_status_t printemps_option_set_tabu_search_time_max(
    printemps_option_t *option, double value);
printemps_status_t printemps_option_set_initial_tabu_tenure(
    printemps_option_t *option, int value);
printemps_status_t printemps_option_set_tabu_mode(printemps_option_t  *option,
                                                  printemps_tabu_mode_t value);

/*****************************************************************************/
/* Solve                                                                     */
/*****************************************************************************/
/* `option` may be NULL to use default options. */
printemps_status_t printemps_solve(printemps_model_t        *model,
                                   const printemps_option_t *option,
                                   printemps_result_t      **out_result);
printemps_status_t printemps_result_free(printemps_result_t *result);

/*****************************************************************************/
/* Result accessors                                                          */
/*****************************************************************************/
printemps_status_t printemps_result_objective(const printemps_result_t *result,
                                              double *out_value);
printemps_status_t printemps_result_total_violation(
    const printemps_result_t *result, double *out_value);
/* *out_value is set to 1 if feasible, 0 otherwise. */
printemps_status_t printemps_result_is_feasible(
    const printemps_result_t *result, int *out_value);
printemps_status_t printemps_result_elapsed_time(
    const printemps_result_t *result, double *out_value);
printemps_status_t printemps_result_status_int(
    const printemps_result_t *result, printemps_status_field_t field,
    long *out_value);

/*
 * Look up named value proxies in the solution. The returned proxy borrows
 * from `result` and is valid until printemps_result_free(result).
 */
printemps_status_t printemps_result_variables(
    const printemps_result_t *result, const char *name,
    printemps_int_value_proxy_t **out_proxy);
printemps_status_t printemps_result_expressions(
    const printemps_result_t *result, const char *name,
    printemps_double_value_proxy_t **out_proxy);
printemps_status_t printemps_result_constraints(
    const printemps_result_t *result, const char *name,
    printemps_double_value_proxy_t **out_proxy);
printemps_status_t printemps_result_violations(
    const printemps_result_t *result, const char *name,
    printemps_double_value_proxy_t **out_proxy);

/* Integer value proxy access. */
printemps_status_t printemps_int_value_proxy_value(
    const printemps_int_value_proxy_t *proxy, int flat_index, int *out_value);
printemps_status_t printemps_int_value_proxy_value_nd(
    const printemps_int_value_proxy_t *proxy, const int *index, int ndim,
    int *out_value);
printemps_status_t printemps_int_value_proxy_num_elements(
    const printemps_int_value_proxy_t *proxy, int *out_count);
printemps_status_t printemps_int_value_proxy_shape(
    const printemps_int_value_proxy_t *proxy, int *out_shape, int *out_ndim);

/* Double value proxy access. */
printemps_status_t printemps_double_value_proxy_value(
    const printemps_double_value_proxy_t *proxy, int flat_index,
    double *out_value);
printemps_status_t printemps_double_value_proxy_value_nd(
    const printemps_double_value_proxy_t *proxy, const int *index, int ndim,
    double *out_value);
printemps_status_t printemps_double_value_proxy_num_elements(
    const printemps_double_value_proxy_t *proxy, int *out_count);
printemps_status_t printemps_double_value_proxy_shape(
    const printemps_double_value_proxy_t *proxy, int *out_shape,
    int *out_ndim);

/* Write the solution to disk (parity with the C++ API). */
printemps_status_t printemps_result_write_json_by_name(
    const printemps_result_t *result, const char *path);
printemps_status_t printemps_result_write_json_by_array(
    const printemps_result_t *result, const char *path);
printemps_status_t printemps_result_write_solution(
    const printemps_result_t *result, const char *path);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* PRINTEMPS_C_H */

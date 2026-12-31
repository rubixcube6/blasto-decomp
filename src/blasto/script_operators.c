/* script_operators.c: the operators of the script language, one native each.  An operator works on the running thread's `result` and on its
   argument, or on a value a script saved before (gp_result_save); the native leaves its answer in `result` and returns 2: go on with
   the next instruction. */
#include "blasto.h"	/* the script engine's records, the arguments */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Script native: result = argument. */
int gp_load(void)
{
	gp_thread->result = gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result && argument. */
int gp_logical_and(void)
{
	gp_thread->result = gp_thread->result && gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result || argument. */
int gp_logical_or(void)
{
	gp_thread->result = gp_thread->result || gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result == argument. */
int gp_equal(void)
{
	gp_thread->result = gp_thread->result == gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result != argument. */
int gp_not_equal(void)
{
	gp_thread->result = gp_thread->result != gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result >> argument. */
int gp_shift_right(void)
{
	gp_thread->result = gp_thread->result >> gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result << argument. */
int gp_shift_left(void)
{
	gp_thread->result = gp_thread->result << gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result >= argument. */
int gp_greater_or_equal(void)
{
	gp_thread->result = gp_thread->result >= gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result <= argument. */
int gp_less_or_equal(void)
{
	gp_thread->result = gp_thread->result <= gp_arg0;
	return GP_NEXT;
}

/* Script native: argument++. */
int gp_increment(void)
{
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_arg0 + 1;
	else
		*(int *)gp_arguments[0].address = gp_arg0 + 1;
	return GP_NEXT;
}

/* Script native: argument--. */
int gp_decrement(void)
{
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_arg0 - 1;
	else
		*(int *)gp_arguments[0].address = gp_arg0 - 1;
	return GP_NEXT;
}

/* Script native: result = result + argument. */
int gp_add(void)
{
	gp_thread->result = gp_thread->result + gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result - argument. */
int gp_subtract(void)
{
	gp_thread->result = gp_thread->result - gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result * argument. */
int gp_multiply(void)
{
	gp_thread->result = gp_thread->result * gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result / argument. */
int gp_divide(void)
{
	gp_thread->result = gp_thread->result / gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result & argument. */
int gp_bit_and(void)
{
	gp_thread->result = gp_thread->result & gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result | argument. */
int gp_bit_or(void)
{
	gp_thread->result = gp_thread->result | gp_arg0;
	return GP_NEXT;
}

/* Never written; no script calls it. */
int gp_unfinished_operator_400(void) {}

/* Script native: result = result < argument. */
int gp_less(void)
{
	gp_thread->result = gp_thread->result < gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result > argument. */
int gp_greater(void)
{
	gp_thread->result = gp_thread->result > gp_arg0;
	return GP_NEXT;
}

/* Script native: result = result % argument. */
int gp_remainder(void)
{
	gp_thread->result = gp_thread->result % gp_arg0;
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_396(void) {}
int gp_unfinished_operator_395(void) {}
int gp_unfinished_operator_394(void) {}

/* Script native: result = the smaller of result and argument. */
int gp_minimum(void)
{
	if (gp_thread->result > gp_arg0)
		gp_thread->result = gp_arg0;
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_392(void) {}
int gp_unfinished_operator_391(void) {}
int gp_unfinished_operator_390(void) {}

/* Script native: result = result && saved. */
int gp_logical_and_saved(void)
{
	int saved = gp_stack_pop(&gp_thread->return_stack);

	gp_thread->result = gp_thread->result && saved;
	return GP_NEXT;
}

/* Script native: result = result || saved, which `|` does as well when any value but 0 is true. */
int gp_logical_or_saved(void)
{
	gp_thread->result = gp_thread->result | gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result == saved. */
int gp_equal_saved(void)
{
	gp_thread->result = gp_thread->result == gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result != saved. */
int gp_not_equal_saved(void)
{
	gp_thread->result = gp_thread->result != gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = saved >> result. */
int gp_shift_right_saved(void)
{
	gp_thread->result = gp_stack_pop(&gp_thread->return_stack) >> gp_thread->result;
	return GP_NEXT;
}

/* Never written; no script calls it. */
int gp_unfinished_operator_384(void) {}

/* Script native: result = result <= saved. */
int gp_less_or_equal_saved(void)
{
	gp_thread->result = gp_thread->result <= gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result >= saved. */
int gp_greater_or_equal_saved(void)
{
	gp_thread->result = gp_thread->result >= gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result + saved. */
int gp_add_saved(void)
{
	gp_thread->result = gp_thread->result + gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = saved - result. */
int gp_subtract_saved(void)
{
	gp_thread->result = gp_stack_pop(&gp_thread->return_stack) - gp_thread->result;
	return GP_NEXT;
}

/* Script native: result = result * saved. */
int gp_multiply_saved(void)
{
	gp_thread->result = gp_thread->result * gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = saved / result. */
int gp_divide_saved(void)
{
	gp_thread->result = gp_stack_pop(&gp_thread->return_stack) / gp_thread->result;
	return GP_NEXT;
}

/* Script native: result = result & saved. */
int gp_bit_and_saved(void)
{
	gp_thread->result = gp_thread->result & gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result | saved. */
int gp_bit_or_saved(void)
{
	gp_thread->result = gp_thread->result | gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result ^ saved. */
int gp_bit_xor_saved(void)
{
	gp_thread->result = gp_thread->result ^ gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result > saved. */
int gp_greater_saved(void)
{
	gp_thread->result = gp_thread->result > gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: result = result < saved. */
int gp_less_saved(void)
{
	gp_thread->result = gp_thread->result < gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_372(void) {}
int gp_unfinished_operator_371(void) {}

/* Script native: result = the larger of saved and result. */
int gp_maximum_saved(void)
{
	int saved = gp_stack_pop(&gp_thread->return_stack);

	if (saved >= gp_thread->result)
		gp_thread->result = saved;
	return GP_NEXT;
}

/* Script native: result = the smaller of saved and result. */
int gp_minimum_saved(void)
{
	int saved = gp_stack_pop(&gp_thread->return_stack);

	if (saved <= gp_thread->result)
		gp_thread->result = saved;
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_368(void) {}
int gp_unfinished_operator_367(void) {}

/* Script native: result = argument, pushed with the address it came from. */
int gp_load_push(void)
{
	gp_thread->result = gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, gp_arguments[0].address);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_365(void) {}
int gp_unfinished_operator_364(void) {}
int gp_unfinished_operator_363(void) {}
int gp_unfinished_operator_362(void) {}

/* Script native: result = result >> argument, pushed. */
int gp_shift_right_push(void)
{
	gp_thread->result = gp_thread->result >> gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result << argument, pushed. */
int gp_shift_left_push(void)
{
	gp_thread->result = gp_thread->result << gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_359(void) {}
int gp_unfinished_operator_358(void) {}
int gp_unfinished_operator_357(void) {}
int gp_unfinished_operator_356(void) {}

/* Script native: result = result + argument, pushed. */
int gp_add_push(void)
{
	gp_thread->result = gp_thread->result + gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result - argument, pushed. */
int gp_subtract_push(void)
{
	gp_thread->result = gp_thread->result - gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result * argument, pushed. */
int gp_multiply_push(void)
{
	gp_thread->result = gp_thread->result * gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result / argument, pushed. */
int gp_divide_push(void)
{
	gp_thread->result = gp_thread->result / gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result & argument, pushed. */
int gp_bit_and_push(void)
{
	gp_thread->result = gp_thread->result & gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result | argument, pushed. */
int gp_bit_or_push(void)
{
	gp_thread->result = gp_thread->result | gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result ^ argument, pushed. */
int gp_bit_xor_push(void)
{
	gp_thread->result = gp_thread->result ^ gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_348(void) {}
int gp_unfinished_operator_347(void) {}

/* Script native: result = result % argument, pushed. */
int gp_remainder_push(void)
{
	gp_thread->result = gp_thread->result % gp_arg0;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written (the unlisted ones are in no table); no script calls them. */
int gp_unfinished_operator_345(void) {}
int gp_unfinished_operator_344(void) {}
int gp_unfinished_operator_343(void) {}
int gp_unfinished_operator_342(void) {}
int gp_unfinished_operator_341(void) {}
int gp_unfinished_operator_340(void) {}
int gp_unfinished_operator_339(void) {}
int gp_unfinished_operator_338(void) {}
int gp_unfinished_operator_337(void) {}
int gp_unfinished_operator_336(void) {}
int gp_unfinished_operator_335(void) {}
int gp_unfinished_operator_334(void) {}
int gp_unfinished_operator_333(void) {}
int gp_unfinished_operator_332(void) {}
void gp_unfinished_operator_unlisted_1(void) {}
void gp_unfinished_operator_unlisted_2(void) {}

/* Script native: result = result + saved, pushed. */
int gp_add_saved_push(void)
{
	gp_thread->result = gp_thread->result + gp_stack_pop(&gp_thread->return_stack);
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = saved - result, pushed. */
int gp_subtract_saved_push(void)
{
	gp_thread->result = gp_stack_pop(&gp_thread->return_stack) - gp_thread->result;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result * saved, pushed. */
int gp_multiply_saved_push(void)
{
	gp_thread->result = gp_thread->result * gp_stack_pop(&gp_thread->return_stack);
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = saved / result, pushed. */
int gp_divide_saved_push(void)
{
	gp_thread->result = gp_stack_pop(&gp_thread->return_stack) / gp_thread->result;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result & saved, pushed. */
int gp_bit_and_saved_push(void)
{
	gp_thread->result = gp_thread->result & gp_stack_pop(&gp_thread->return_stack);
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = result | saved, pushed. */
int gp_bit_or_saved_push(void)
{
	gp_thread->result = gp_thread->result | gp_stack_pop(&gp_thread->return_stack);
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_317(void) {}
int gp_unfinished_operator_316(void) {}
int gp_unfinished_operator_315(void) {}
int gp_unfinished_operator_313(void) {}
int gp_unfinished_operator_310(void) {}
int gp_unfinished_operator_308(void) {}
int gp_unfinished_operator_307(void) {}
int gp_unfinished_operator_306(void) {}
int gp_unfinished_operator_305(void) {}

/* Script native: argument += result: the variable and result take it. */
int gp_add_assign(void)
{
	gp_thread->result = gp_thread->result + gp_arg0;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument -= result: the variable and result take it. */
int gp_subtract_assign(void)
{
	gp_thread->result = gp_arg0 - gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument /= result: the variable and result take it. */
int gp_divide_assign(void)
{
	gp_thread->result = gp_arg0 / gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument *= result: the variable and result take it. */
int gp_multiply_assign(void)
{
	gp_thread->result = gp_thread->result * gp_arg0;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Never written; no script calls it. */
int gp_unfinished_operator_280(void) {}

/* Script native: argument &= result: the variable and result take it. */
int gp_bit_and_assign(void)
{
	gp_thread->result = gp_arg0 & gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument ^= result: the variable and result take it. */
int gp_bit_xor_assign(void)
{
	gp_thread->result = gp_arg0 ^ gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument |= result: the variable and result take it. */
int gp_bit_or_assign(void)
{
	gp_thread->result = gp_thread->result | gp_arg0;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument = result. */
int gp_assign(void)
{
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument >>= result: the variable and result take it. */
int gp_shift_right_assign(void)
{
	gp_thread->result = gp_arg0 >> gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Script native: argument <<= result: the variable and result take it. */
int gp_shift_left_assign(void)
{
	gp_thread->result = gp_arg0 << gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_273(void) {}
int gp_unfinished_operator_272(void) {}
int gp_unfinished_operator_271(void) {}
int gp_unfinished_operator_270(void) {}
int gp_unfinished_operator_269(void) {}
int gp_unfinished_operator_268(void) {}
int gp_unfinished_operator_267(void) {}
int gp_unfinished_operator_266(void) {}
int gp_unfinished_operator_265(void) {}
int gp_unfinished_operator_264(void) {}
int gp_unfinished_operator_263(void) {}
int gp_unfinished_operator_262(void) {}

/* Script native: argument += result, pushed. */
int gp_add_assign_push(void)
{
	gp_thread->result = gp_arg0 + gp_thread->result;
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_260(void) {}
int gp_unfinished_operator_259(void) {}
int gp_unfinished_operator_258(void) {}
int gp_unfinished_operator_257(void) {}
int gp_unfinished_operator_256(void) {}
int gp_unfinished_operator_255(void) {}
int gp_unfinished_operator_254(void) {}

/* Script native: argument = result, pushed. */
int gp_assign_push(void)
{
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_thread->result;
	else
		*(int *)gp_arguments[0].address = gp_thread->result;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_252(void) {}
int gp_unfinished_operator_251(void) {}
int gp_unfinished_operator_250(void) {}
int gp_unfinished_operator_331(void) {}
int gp_unfinished_operator_330(void) {}
int gp_unfinished_operator_329(void) {}
int gp_unfinished_operator_328(void) {}
int gp_unfinished_operator_327(void) {}
int gp_unfinished_operator_326(void) {}
int gp_unfinished_operator_325(void) {}
int gp_unfinished_operator_324(void) {}
int gp_unfinished_operator_314(void) {}
int gp_unfinished_operator_312(void) {}
int gp_unfinished_operator_311(void) {}
int gp_unfinished_operator_309(void) {}

/* Script native: saves result for an operator further on. */
int gp_result_save(void)
{
	gp_stack_push(&gp_thread->return_stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_285(void) {}
int gp_unfinished_operator_286(void) {}
int gp_unfinished_operator_287(void) {}
int gp_unfinished_operator_288(void) {}
int gp_unfinished_operator_289(void) {}
int gp_unfinished_operator_290(void) {}
int gp_unfinished_operator_291(void) {}

/* Script native: result = -result, pushed. */
int gp_negate_push(void)
{
	gp_thread->result = -gp_thread->result;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Script native: result = !result, pushed. */
int gp_logical_not_push(void)
{
	gp_thread->result = !gp_thread->result;
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Never written; no script calls it. */
int gp_unfinished_operator_294(void) {}

/* Script native: pushes result: an argument or a local variable. */
int gp_result_push(void)
{
	gp_stack_push(&gp_thread->stack, gp_thread->result, 0);
	return GP_NEXT;
}

/* Operators that were never written; no script calls them. */
int gp_unfinished_operator_295(void) {}
int gp_unfinished_operator_296(void) {}
int gp_unfinished_operator_297(void) {}
int gp_unfinished_operator_298(void) {}
int gp_unfinished_operator_299(void) {}

/* Script native: result = the sign of result: -1, 0 or 1. */
int gp_sign(void)
{
	if (gp_thread->result < 0)
		gp_thread->result = -1;
	else if (gp_thread->result > 0)
		gp_thread->result = 1;
	else
		gp_thread->result = 0;
	return GP_NEXT;
}

/* Script native: result without its sign. */
int gp_absolute(void)
{
	if (gp_thread->result < 0)
		gp_thread->result = -gp_thread->result;
	return GP_NEXT;
}

/* Script native: result = -result. */
int gp_negate(void)
{
	gp_thread->result = -gp_thread->result;
	return GP_NEXT;
}

/* Script native: result = !result. */
int gp_logical_not(void)
{
	gp_thread->result = !gp_thread->result;
	return GP_NEXT;
}

/* Script native: result = ~result. */
int gp_bit_not(void)
{
	gp_thread->result = ~gp_thread->result;
	return GP_NEXT;
}

/* Script native: unless result is argument 0, goes on at instruction argument 1 (a negative answer is a jump). */
int gp_jump_unless_equal(void)
{
	if (gp_thread->result != gp_arg0)
		return -gp_arg1;
	return GP_NEXT;
}

/* Script native: makes room for the local variables of a script: pushes zeros until the thread (or, inside a call, the call) has argument 0 of them. */
int gp_locals_reserve(void)
{
	int missing;
	int used;
	StackSegment *segment;

	if (gp_thread->return_stack == 0) {
		missing = gp_arg0;
		used = 0;
		for (segment = gp_thread->stack; segment != 0; segment = segment->next)
			used += segment->count;
		missing -= used;
	} else
		missing = gp_arg0 - gp_stack_value(&gp_thread->return_stack, -1);
	if (missing < 0)
		return GP_NEXT;
	if (gp_thread->return_stack != 0)
		*(int *)gp_stack_address(&gp_thread->return_stack, -1) = gp_arg0;
	while (missing > 0) {
		gp_stack_push(&gp_thread->stack, 0, 0);
		missing--;
	}
	return GP_NEXT;
}

//== in front
// The C versions, in_c/d3d8/math.c. They have names of their own here, because C++ makes other symbols of the names in this source.
extern "C"
{
	int to_int_in_c(float value) LINKED_AS(d3d_float_to_int);
	float exponential_in_c(float value) LINKED_AS(d3d_exponential);
	float logarithm_in_c(float value) LINKED_AS(d3d_logarithm);
	float inverse_square_root_in_c(float value) LINKED_AS(d3d_inverse_square_root);
	void transform_vector_in_c(float *result, const float *vector, float w, const float *matrix) LINKED_AS(d3d_transform_vector);
	void multiply_matrices_in_c(float *result, const float *a, const float *b) LINKED_AS(d3d_multiply_matrices);
}
//== d3d_float_to_int, all of it
	return to_int_in_c(value);
//== d3d_exponential, all of it
	return exponential_in_c(value);
//== d3d_logarithm, all of it
	return logarithm_in_c(value);
//== d3d_inverse_square_root, all of it
	return inverse_square_root_in_c(value);
//== d3d_transform_vector, all of it
	transform_vector_in_c(result, vector, w, matrix);
//== d3d_multiply_matrices, all of it
	multiply_matrices_in_c(result, a, b);
